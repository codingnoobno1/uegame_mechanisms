#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityAccountCommerceSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricityIdentityProvider : uint8
{
	Google,
	Microsoft
};

USTRUCT(BlueprintType)
struct FTricityStoreProduct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Tricity|Store") FString ProductId;
	UPROPERTY(BlueprintReadOnly, Category="Tricity|Store") FString Name;
	UPROPERTY(BlueprintReadOnly, Category="Tricity|Store") FString Description;
	UPROPERTY(BlueprintReadOnly, Category="Tricity|Store") FString Currency;
	UPROPERTY(BlueprintReadOnly, Category="Tricity|Store") int64 PriceMinor = 0;
	UPROPERTY(BlueprintReadOnly, Category="Tricity|Store") bool bOwned = false;
};

DECLARE_MULTICAST_DELEGATE(FTricityAccountCommerceChanged);

/**
 * Thin, fail-closed client for the first-party account/commerce API.
 * It deliberately stores credentials only in memory and never accepts a price from the UI.
 */
UCLASS()
class TRICITYACCOUNTCOMMERCE_API UTricityAccountCommerceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	FTricityAccountCommerceChanged OnStateChanged;

	UFUNCTION(BlueprintCallable, Category="Tricity|Account") bool IsConfigured() const { return !ApiBaseUrl.IsEmpty(); }
	UFUNCTION(BlueprintCallable, Category="Tricity|Account") bool IsSignedIn() const { return !AccessToken.IsEmpty(); }
	UFUNCTION(BlueprintCallable, Category="Tricity|Account") FString GetStatusMessage() const { return StatusMessage; }
	UFUNCTION(BlueprintCallable, Category="Tricity|Account") FString GetAccountName() const { return AccountName; }
	const TArray<FTricityStoreProduct>& GetCatalog() const { return Catalog; }

	UFUNCTION(BlueprintCallable, Category="Tricity|Account") void BeginSignIn(ETricityIdentityProvider Provider);
	UFUNCTION(BlueprintCallable, Category="Tricity|Account") void SignOut();
	UFUNCTION(BlueprintCallable, Category="Tricity|Store") void RefreshCatalog();
	UFUNCTION(BlueprintCallable, Category="Tricity|Store") void BeginPurchase(const FString& ProductId);

private:
	FString ApiBaseUrl;
	FString AccountName;
	FString StatusMessage;
	FString AccessToken;
	FString AuthSessionId;
	FString AuthPollToken;
	FString AuthUserCode;
	FString PendingOrderId;
	FString PaymentPollToken;
	TArray<FTricityStoreProduct> Catalog;
	FTSTicker::FDelegateHandle PollTickerHandle;
	TSharedPtr<class IHttpRequest, ESPMode::ThreadSafe> ActiveRequest;
	bool bRequestInFlight = false;
	bool bPollingAuth = false;
	bool bPollingOrder = false;

	FString MakeUrl(const FString& Path) const;
	bool IsTrustedFirstPartyUrl(const FString& Url) const;
	void SetStatus(const FString& Message);
	void SendJsonRequest(const FString& Verb, const FString& Path, const FString& Body,
		const FString& BearerToken, TFunction<void(int32, const TSharedPtr<class FJsonObject>&)> Completion);
	void StartPollTicker();
	void StopPollTicker();
	bool PollPendingWork(float DeltaSeconds);
	void PollAuthSession();
	void PollPaymentOrder();
};
