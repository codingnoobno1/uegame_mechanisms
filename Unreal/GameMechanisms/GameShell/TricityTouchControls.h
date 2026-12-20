// Tricity: on-screen touch controls for phones (Android test build).
//
// * Left: the engine's virtual thumbstick (Gamepad_LeftX / LeftY). The car's IMC maps LeftX to steering,
//   the ThirdPerson IMC maps Left2D to walking, so the same stick steers and walks.
// * Right: labelled buttons that press the same keys as the keyboard, through
//   UGameViewportClient::InputKey (the path the drive-test harness proved): GAS = W, BRAKE = S
//   (reverse when stopped), HANDBRAKE = Space, RESET = BackSpace, and E = get in / get out
//   (UTricityVehicleEnterExitSubsystem). On foot only E and JUMP (Space) show.
//
// Active on Android/iOS, or on Windows with -TricityTouchControls (to look at it with a mouse).
// -NoTricityTouchControls turns it off.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityTouchControls.generated.h"

class SWidget;
class UTouchInterface;

UCLASS()
class AMITYHORROR_API UTricityTouchControlsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** Screen-space (desktop pixel) centre of the button that sends Key; false if there is none or it
	 *  has not been laid out yet. Lets the drive-test harness put synthetic touches on the buttons. */
	bool GetButtonScreenCenter(const FKey& Key, FVector2D& OutScreen) const;

private:
	void Setup();

	UPROPERTY(Transient)
	TObjectPtr<UTouchInterface> StickOnly;

	TSharedPtr<SWidget> Overlay;
	/** Our own copy of the engine's virtual joystick, mounted ABOVE the HUD layers (see Setup). */
	TSharedPtr<class SVirtualJoystick> Joystick;
	TMap<FKey, TWeakPtr<SWidget>> Buttons;
	bool bSetup = false;
};
