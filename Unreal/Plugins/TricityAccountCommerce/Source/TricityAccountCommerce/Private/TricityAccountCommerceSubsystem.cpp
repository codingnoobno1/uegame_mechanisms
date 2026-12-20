#include "TricityAccountCommerceSubsystem.h"

#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/PlatformProcess.h"
#include "Containers/Ticker.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace TricityCommercePrivate
{
	static FString ProviderName(ETricityIdentityProvider Provider)
	{
		return Provider == ETricityIdentityProvider::Google ? TEXT("google") : TEXT("microsoft");
	}

	static FString SerializeJson(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	static TSharedPtr<FJsonObject> ParseJson(const FString& Text)
	{
		TSharedPtr<FJsonObject> Object;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		FJsonSerializer::Deserialize(Reader, Object);
		return Object;
	}
}

void UTricityAccountCommerceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	GConfig->GetString(TEXT("TricityAccountCommerce"), TEXT("ApiBaseUrl"), ApiBaseUrl, GGameIni);
	ApiBaseUrl.TrimStartAndEndInline();
	while (ApiBaseUrl.EndsWith(TEXT("/"))) { ApiBaseUrl.LeftChopInline(1); }

	if (!ApiBaseUrl.IsEmpty() && !ApiBaseUrl.StartsWith(TEXT("https://")))
	{
		bool bLocalDev = false;
#if !UE_BUILD_SHIPPING
		if (ApiBaseUrl.StartsWith(TEXT("http://")))
		{
			FString Authority = ApiBaseUrl.Mid(7);
			int32 PathStart = INDEX_NONE;
			if (Authority.FindChar(TEXT('/'), PathStart)) { Authority.LeftInline(PathStart); }
			Authority = Authority.ToLower();
			FString Host = Authority;
			int32 PortStart = INDEX_NONE;
			if (Authority.FindChar(TEXT(':'), PortStart))
			{
				Host = Authority.Left(PortStart);
				const FString Port = Authority.Mid(PortStart + 1);
				bLocalDev = !Port.IsEmpty() && Port.IsNumeric() &&
					(Host == TEXT("localhost") || Host == TEXT("127.0.0.1"));
			}
			else
			{
				bLocalDev = Host == TEXT("localhost") || Host == TEXT("127.0.0.1");
			}
		}
#endif
		if (!bLocalDev)
		{
			ApiBaseUrl.Reset();
		}
	}

	StatusMessage = ApiBaseUrl.IsEmpty()
		? TEXT("Account service is not configured. Sign-in and purchases are disabled.")
		: TEXT("Not signed in. Sign in to load your account and store.");
}

void UTricityAccountCommerceSubsystem::Deinitialize()
{
	StopPollTicker();
	if (ActiveRequest.IsValid())
	{
		ActiveRequest->CancelRequest();
		ActiveRequest.Reset();
	}
	AccessToken.Reset();
	AuthPollToken.Reset();
	AuthSessionId.Reset();
	AuthUserCode.Reset();
	PendingOrderId.Reset();
	PaymentPollToken.Reset();
	Super::Deinitialize();
}

FString UTricityAccountCommerceSubsystem::MakeUrl(const FString& Path) const
{
	return ApiBaseUrl + (Path.StartsWith(TEXT("/")) ? Path : TEXT("/") + Path);
}

bool UTricityAccountCommerceSubsystem::IsTrustedFirstPartyUrl(const FString& Url) const
{
	if (ApiBaseUrl.IsEmpty()) { return false; }
	const bool bBaseIsHttps = ApiBaseUrl.StartsWith(TEXT("https://"));
	const bool bUrlUsesExpectedScheme = bBaseIsHttps
		? Url.StartsWith(TEXT("https://"))
		: Url.StartsWith(TEXT("http://"));
	if (!bUrlUsesExpectedScheme) { return false; }
#if UE_BUILD_SHIPPING
	if (!bBaseIsHttps) { return false; }
#endif
	auto Origin = [](const FString& Value)
	{
		FString Remainder = Value;
		Remainder.RemoveFromStart(Value.StartsWith(TEXT("https://")) ? TEXT("https://") : TEXT("http://"));
		int32 End = INDEX_NONE;
		if (Remainder.FindChar(TEXT('/'), End)) { Remainder.LeftInline(End); }
		return Remainder.ToLower();
	};
	return Origin(Url) == Origin(ApiBaseUrl);
}

void UTricityAccountCommerceSubsystem::SetStatus(const FString& Message)
{
	StatusMessage = Message;
	OnStateChanged.Broadcast();
}

void UTricityAccountCommerceSubsystem::SendJsonRequest(const FString& Verb, const FString& Path, const FString& Body,
	const FString& BearerToken, TFunction<void(int32, const TSharedPtr<FJsonObject>&)> Completion)
{
	if (ApiBaseUrl.IsEmpty())
	{
		SetStatus(TEXT("Account service is not configured. No request was sent."));
		return;
	}
	if (bRequestInFlight)
	{
		SetStatus(TEXT("Please wait for the current account request to finish."));
		return;
	}

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(MakeUrl(Path));
	Request->SetVerb(Verb);
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("X-Client-Request-Id"), FGuid::NewGuid().ToString(EGuidFormats::Digits));
	if (!BearerToken.IsEmpty()) { Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + BearerToken); }
	if (!Body.IsEmpty()) { Request->SetContentAsString(Body); }

	bRequestInFlight = true;
	ActiveRequest = Request;
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[this, Completion = MoveTemp(Completion)](FHttpRequestPtr, FHttpResponsePtr Response, bool bSucceeded) mutable
		{
			bRequestInFlight = false;
			ActiveRequest.Reset();
			if (!bSucceeded || !Response.IsValid())
			{
				Completion(0, nullptr);
				return;
			}
			Completion(Response->GetResponseCode(), TricityCommercePrivate::ParseJson(Response->GetContentAsString()));
		});
	if (!Request->ProcessRequest())
	{
		bRequestInFlight = false;
		ActiveRequest.Reset();
		SetStatus(TEXT("Could not start the secure account request."));
	}
}

void UTricityAccountCommerceSubsystem::BeginSignIn(ETricityIdentityProvider Provider)
{
	if (ApiBaseUrl.IsEmpty()) { SetStatus(TEXT("Account service is not configured. Sign-in is unavailable.")); return; }
	if (IsSignedIn()) { SetStatus(TEXT("You are already signed in.")); return; }
	if (bPollingAuth) { SetStatus(TEXT("Sign-in is already waiting for browser approval.")); return; }
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("provider"), TricityCommercePrivate::ProviderName(Provider));
	Payload->SetStringField(TEXT("client_request_id"), FGuid::NewGuid().ToString(EGuidFormats::Digits));
	SetStatus(TEXT("Starting secure sign-in…"));
	SendJsonRequest(TEXT("POST"), TEXT("/v1/auth/native/sessions"), TricityCommercePrivate::SerializeJson(Payload), TEXT(""),
		[this](int32 Code, const TSharedPtr<FJsonObject>& Json)
		{
			FString VerifyUrl;
			if (Code != 201 || !Json.IsValid() ||
				!Json->TryGetStringField(TEXT("session_id"), AuthSessionId) ||
				!Json->TryGetStringField(TEXT("poll_token"), AuthPollToken) ||
				!Json->TryGetStringField(TEXT("user_code"), AuthUserCode) ||
				!Json->TryGetStringField(TEXT("verification_url"), VerifyUrl) ||
				!IsTrustedFirstPartyUrl(VerifyUrl))
			{
				AuthSessionId.Reset(); AuthPollToken.Reset(); AuthUserCode.Reset();
				SetStatus(TEXT("Sign-in could not be started. Check the account service."));
				return;
			}
			FPlatformProcess::LaunchURL(*VerifyUrl, nullptr, nullptr);
			bPollingAuth = true;
			SetStatus(FString::Printf(TEXT("Finish sign-in in the browser and confirm code %s. This game will update automatically."), *AuthUserCode));
			StartPollTicker();
		});
}

void UTricityAccountCommerceSubsystem::SignOut()
{
	if (!AccessToken.IsEmpty() && !bRequestInFlight)
	{
		const FString TokenToRevoke = AccessToken;
		SendJsonRequest(TEXT("POST"), TEXT("/v1/auth/sessions/revoke"), TEXT("{}"), TokenToRevoke,
			[](int32, const TSharedPtr<FJsonObject>&) {});
	}
	StopPollTicker();
	AccessToken.Reset(); AccountName.Reset(); AuthSessionId.Reset(); AuthPollToken.Reset(); AuthUserCode.Reset(); PendingOrderId.Reset();
	Catalog.Reset(); PaymentPollToken.Reset(); bPollingAuth = false; bPollingOrder = false;
	SetStatus(TEXT("Signed out. No account token was saved on this device."));
}

void UTricityAccountCommerceSubsystem::RefreshCatalog()
{
	if (!IsSignedIn()) { SetStatus(TEXT("Sign in before loading the store.")); return; }
	SetStatus(TEXT("Loading products from the account service…"));
	SendJsonRequest(TEXT("GET"), TEXT("/v1/catalog"), TEXT(""), AccessToken,
		[this](int32 Code, const TSharedPtr<FJsonObject>& Json)
		{
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Code != 200 || !Json.IsValid() || !Json->TryGetArrayField(TEXT("products"), Items) || !Items)
			{
				SetStatus(TEXT("Could not load the store catalog.")); return;
			}
			Catalog.Reset();
			for (const TSharedPtr<FJsonValue>& Item : *Items)
			{
				const TSharedPtr<FJsonObject> Product = Item.IsValid() ? Item->AsObject() : nullptr;
				if (!Product.IsValid()) { continue; }
				FTricityStoreProduct P;
				const bool bHasProductId = Product->TryGetStringField(TEXT("product_id"), P.ProductId);
				const bool bHasName = Product->TryGetStringField(TEXT("name"), P.Name);
				Product->TryGetStringField(TEXT("description"), P.Description);
				const bool bHasCurrency = Product->TryGetStringField(TEXT("currency"), P.Currency);
				double PriceMinor = 0.0;
				const bool bHasPrice = Product->TryGetNumberField(TEXT("price_minor"), PriceMinor);
				const bool bHasOwned = Product->TryGetBoolField(TEXT("owned"), P.bOwned);
				const bool bValidPrice = bHasPrice && FMath::IsFinite(PriceMinor) && PriceMinor >= 0.0 &&
					PriceMinor <= 9.0e15 && FMath::IsNearlyEqual(PriceMinor, FMath::FloorToDouble(PriceMinor));
				if (bValidPrice)
				{
					P.PriceMinor = static_cast<int64>(PriceMinor);
				}
				if (bHasProductId && bHasName && bHasCurrency && bHasOwned && bValidPrice &&
					!P.ProductId.IsEmpty() && P.ProductId.Len() <= 128 && !P.Name.IsEmpty() &&
					P.Currency == TEXT("INR"))
				{
					Catalog.Add(MoveTemp(P));
				}
			}
			SetStatus(FString::Printf(TEXT("Store loaded: %d products. Prices and ownership are server supplied."), Catalog.Num()));
		});
}

void UTricityAccountCommerceSubsystem::BeginPurchase(const FString& ProductId)
{
	if (!IsSignedIn()) { SetStatus(TEXT("Sign in before purchasing.")); return; }
	if (ProductId.IsEmpty()) { SetStatus(TEXT("This product cannot be purchased.")); return; }
	if (!PendingOrderId.IsEmpty()) { SetStatus(TEXT("A checkout is already pending. Verify its status before starting another.")); return; }
	const FTricityStoreProduct* Product = Catalog.FindByPredicate([&ProductId](const FTricityStoreProduct& Candidate)
	{
		return Candidate.ProductId == ProductId;
	});
	if (!Product || Product->bOwned) { SetStatus(TEXT("This product is not available for purchase on this account.")); return; }
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("product_id"), ProductId); // No client price or entitlement fields.
	Payload->SetStringField(TEXT("idempotency_key"), FGuid::NewGuid().ToString(EGuidFormats::Digits));
	SetStatus(TEXT("Creating a server-priced order…"));
	SendJsonRequest(TEXT("POST"), TEXT("/v1/payments/orders"), TricityCommercePrivate::SerializeJson(Payload), AccessToken,
		[this](int32 Code, const TSharedPtr<FJsonObject>& Json)
		{
			FString CheckoutUrl;
			if (Code != 201 || !Json.IsValid() ||
				!Json->TryGetStringField(TEXT("order_id"), PendingOrderId) ||
				!Json->TryGetStringField(TEXT("status_token"), PaymentPollToken) ||
				!Json->TryGetStringField(TEXT("checkout_url"), CheckoutUrl) ||
				!IsTrustedFirstPartyUrl(CheckoutUrl))
			{
				PendingOrderId.Reset(); PaymentPollToken.Reset(); SetStatus(TEXT("Secure checkout could not be started.")); return;
			}
			FPlatformProcess::LaunchURL(*CheckoutUrl, nullptr, nullptr);
			bPollingOrder = true;
			SetStatus(TEXT("Checkout opened in your browser. This game will show success only after server verification."));
			StartPollTicker();
		});
}

void UTricityAccountCommerceSubsystem::StartPollTicker()
{
	if (!PollTickerHandle.IsValid())
	{
		PollTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,
			&UTricityAccountCommerceSubsystem::PollPendingWork), 2.0f);
	}
}

void UTricityAccountCommerceSubsystem::StopPollTicker()
{
	if (PollTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PollTickerHandle);
		PollTickerHandle.Reset();
	}
}

bool UTricityAccountCommerceSubsystem::PollPendingWork(float)
{
	if (!bPollingAuth && !bPollingOrder) { PollTickerHandle.Reset(); return false; }
	if (bRequestInFlight) { return true; }
	if (bPollingAuth) { PollAuthSession(); }
	else if (bPollingOrder) { PollPaymentOrder(); }
	return bPollingAuth || bPollingOrder;
}

void UTricityAccountCommerceSubsystem::PollAuthSession()
{
	if (AuthSessionId.IsEmpty() || AuthPollToken.IsEmpty()) { bPollingAuth = false; return; }
	const FString Path = FString::Printf(TEXT("/v1/auth/native/sessions/%s"), *FGenericPlatformHttp::UrlEncode(AuthSessionId));
	SendJsonRequest(TEXT("GET"), Path, TEXT(""), AuthPollToken,
		[this](int32 Code, const TSharedPtr<FJsonObject>& Json)
		{
			FString State;
			if (Code == 429 || Code == 202) { return; }
			if (Code != 200 || !Json.IsValid() || !Json->TryGetStringField(TEXT("status"), State))
			{
				bPollingAuth = false; AuthPollToken.Reset(); AuthSessionId.Reset();
				SetStatus(TEXT("Sign-in session expired or could not be verified. Please try again.")); return;
			}
			if (State == TEXT("pending")) { return; }
			bPollingAuth = false; AuthPollToken.Reset(); AuthSessionId.Reset();
			if (State == TEXT("complete") && Json->TryGetStringField(TEXT("access_token"), AccessToken) && !AccessToken.IsEmpty())
			{
				Json->TryGetStringField(TEXT("account_name"), AccountName);
				SetStatus(TEXT("Signed in. Loading your server-owned store catalog…"));
				RefreshCatalog();
			}
			else { AccessToken.Reset(); AccountName.Reset(); SetStatus(TEXT("Sign-in was not completed.")); }
		});
}

void UTricityAccountCommerceSubsystem::PollPaymentOrder()
{
	if (PendingOrderId.IsEmpty() || PaymentPollToken.IsEmpty()) { bPollingOrder = false; return; }
	const FString Path = FString::Printf(TEXT("/v1/payments/orders/%s"), *FGenericPlatformHttp::UrlEncode(PendingOrderId));
	SendJsonRequest(TEXT("GET"), Path, TEXT(""), PaymentPollToken,
		[this](int32 Code, const TSharedPtr<FJsonObject>& Json)
		{
			FString State;
			if (Code == 429 || Code == 202) { return; }
			if (Code != 200 || !Json.IsValid() || !Json->TryGetStringField(TEXT("status"), State))
			{
				bPollingOrder = false; PendingOrderId.Reset(); PaymentPollToken.Reset(); SetStatus(TEXT("Could not verify checkout status. Check purchase history before retrying.")); return;
			}
			if (State == TEXT("pending")) { return; }
			bPollingOrder = false; PendingOrderId.Reset(); PaymentPollToken.Reset();
			if (State == TEXT("paid")) { SetStatus(TEXT("Payment verified by the account service. Entitlements are ready.")); RefreshCatalog(); }
			else if (State == TEXT("refunded")) { SetStatus(TEXT("The order was refunded.")); }
			else { SetStatus(TEXT("Payment was not verified. No entitlement was granted.")); }
		});
}
