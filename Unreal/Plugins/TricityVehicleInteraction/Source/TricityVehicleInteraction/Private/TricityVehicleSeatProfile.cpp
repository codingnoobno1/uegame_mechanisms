// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleSeatProfile.h"

DEFINE_LOG_CATEGORY(LogTricityVehicleInteract);

UTricityVehicleSeatProfile::UTricityVehicleSeatProfile()
{
}

int32 UTricityVehicleSeatProfile::FindSeatIndexById(FName SeatId) const
{
	for (int32 Idx = 0; Idx < Seats.Num(); ++Idx)
	{
		if (Seats[Idx].SeatId == SeatId)
		{
			return Idx;
		}
	}
	return INDEX_NONE;
}

int32 UTricityVehicleSeatProfile::FindDoorIndexById(FName DoorId) const
{
	for (int32 Idx = 0; Idx < Doors.Num(); ++Idx)
	{
		if (Doors[Idx].DoorId == DoorId)
		{
			return Idx;
		}
	}
	return INDEX_NONE;
}

int32 UTricityVehicleSeatProfile::FindDriverSeatIndex() const
{
	for (int32 Idx = 0; Idx < Seats.Num(); ++Idx)
	{
		if (Seats[Idx].Role == ETricitySeatRole::Driver)
		{
			return Idx;
		}
	}
	return Seats.Num() > 0 ? 0 : INDEX_NONE;
}

UTricityVehicleSeatProfile* UTricityVehicleSeatProfile::CreateDefaultRHDProfile(UObject* Outer)
{
	UObject* SafeOuter = Outer ? Outer : GetTransientPackage();
	UTricityVehicleSeatProfile* Profile = NewObject<UTricityVehicleSeatProfile>(SafeOuter);
	Profile->Handedness = ETricityDriveHandedness::RightHandDrive;
	Profile->FallbackSteeringCenterLocal = FTransform(FRotator::ZeroRotator, FVector(32.0, 42.0, 82.0));

	// Right-side Driver door (FR, +Y)
	FTricityDoorConfig DoorFR;
	DoorFR.DoorId = TEXT("FR");
	DoorFR.HingeBoneName = TEXT("door_fr");
	DoorFR.Side = ETricityVehicleSide::Right;
	DoorFR.MaxOpenAngleDeg = 65.0f;
	DoorFR.ExteriorHandleSocket = TEXT("DoorHandle_Out_FR");
	DoorFR.InteriorHandleSocket = TEXT("DoorHandle_In_FR");
	DoorFR.FallbackExteriorHandleLocal = FTransform(FVector(-30.0, 104.0, 78.0));
	DoorFR.FallbackInteriorHandleLocal = FTransform(FVector(-25.0, 88.0, 72.0));
	Profile->Doors.Add(DoorFR);

	// Left-side Front Passenger door (FL, -Y)
	FTricityDoorConfig DoorFL;
	DoorFL.DoorId = TEXT("FL");
	DoorFL.HingeBoneName = TEXT("door_fl");
	DoorFL.Side = ETricityVehicleSide::Left;
	DoorFL.MaxOpenAngleDeg = 65.0f;
	DoorFL.ExteriorHandleSocket = TEXT("DoorHandle_Out_FL");
	DoorFL.InteriorHandleSocket = TEXT("DoorHandle_In_FL");
	DoorFL.FallbackExteriorHandleLocal = FTransform(FVector(-30.0, -104.0, 78.0));
	DoorFL.FallbackInteriorHandleLocal = FTransform(FVector(-25.0, -88.0, 72.0));
	Profile->Doors.Add(DoorFL);

	// Seat 0: RHD Driver (+Y Right)
	FTricitySeatDefinition DriverSeat;
	DriverSeat.SeatId = TEXT("FR");
	DriverSeat.Role = ETricitySeatRole::Driver;
	DriverSeat.Side = ETricityVehicleSide::Right;
	DriverSeat.DoorId = TEXT("FR");
	DriverSeat.PairedShuffleSeatId = TEXT("FL");
	DriverSeat.ApproachSocket = TEXT("DoorApproach_FR");
	DriverSeat.SeatSocket = TEXT("Seat_FR");
	DriverSeat.ExitSocket = TEXT("DoorExit_FR");
	DriverSeat.InteriorCameraSocket = TEXT("Camera_Interior_FR");
	DriverSeat.FallbackApproachLocal = FTransform(FRotator(0.0, -90.0, 0.0), FVector(-5.0, 145.0, 0.0));
	DriverSeat.FallbackSeatLocal = FTransform(FRotator::ZeroRotator, FVector(-15.0, 42.0, 36.0));
	DriverSeat.FallbackExitLocal = FTransform(FRotator::ZeroRotator, FVector(-10.0, 155.0, 0.0));
	DriverSeat.bMirrorMontages = true; // Mirrors LHD City Sample source clips to RHD
	DriverSeat.bUsesSteeringWheelIK = true;
	Profile->Seats.Add(DriverSeat);

	// Seat 1: RHD Front Passenger (-Y Left)
	FTricitySeatDefinition PassengerSeat;
	PassengerSeat.SeatId = TEXT("FL");
	PassengerSeat.Role = ETricitySeatRole::FrontPassenger;
	PassengerSeat.Side = ETricityVehicleSide::Left;
	PassengerSeat.DoorId = TEXT("FL");
	PassengerSeat.PairedShuffleSeatId = TEXT("FR");
	PassengerSeat.ApproachSocket = TEXT("DoorApproach_FL");
	PassengerSeat.SeatSocket = TEXT("Seat_FL");
	PassengerSeat.ExitSocket = TEXT("DoorExit_FL");
	PassengerSeat.InteriorCameraSocket = TEXT("Camera_Interior_FL");
	PassengerSeat.FallbackApproachLocal = FTransform(FRotator(0.0, 90.0, 0.0), FVector(-5.0, -145.0, 0.0));
	PassengerSeat.FallbackSeatLocal = FTransform(FRotator::ZeroRotator, FVector(-15.0, -42.0, 36.0));
	PassengerSeat.FallbackExitLocal = FTransform(FRotator::ZeroRotator, FVector(-10.0, -155.0, 0.0));
	PassengerSeat.bMirrorMontages = false;
	PassengerSeat.bUsesSteeringWheelIK = false;
	Profile->Seats.Add(PassengerSeat);

	return Profile;
}

UTricityVehicleSeatProfile* UTricityVehicleSeatProfile::CreateDefaultHeroSedanRHDProfile(UObject* Outer)
{
	UObject* SafeOuter = Outer ? Outer : GetTransientPackage();
	UTricityVehicleSeatProfile* Profile = CreateDefaultRHDProfile(SafeOuter);
	Profile->FallbackSteeringCenterLocal = FTransform(FRotator(-20.0, 0.0, 0.0), FVector(48.0, 40.0, 90.0));

	// Calibrate front seats for 4-door Indian Hero Sedan cabin
	if (Profile->Seats.Num() >= 2)
	{
		Profile->Seats[0].FallbackSeatLocal = FTransform(FRotator::ZeroRotator, FVector(4.0, 42.0, 44.0));
		Profile->Seats[0].FallbackApproachLocal = FTransform(FRotator(0.0, -90.0, 0.0), FVector(12.0, 142.0, 0.0));
		Profile->Seats[0].FallbackExitLocal = FTransform(FRotator::ZeroRotator, FVector(12.0, 152.0, 0.0));
		Profile->Seats[1].FallbackSeatLocal = FTransform(FRotator::ZeroRotator, FVector(4.0, -42.0, 44.0));
		Profile->Seats[1].FallbackApproachLocal = FTransform(FRotator(0.0, 90.0, 0.0), FVector(12.0, -142.0, 0.0));
		Profile->Seats[1].FallbackExitLocal = FTransform(FRotator::ZeroRotator, FVector(12.0, -152.0, 0.0));
	}

	// Rear Right door (RR, +Y) & Rear Left door (RL, -Y)
	FTricityDoorConfig DoorRR;
	DoorRR.DoorId = TEXT("RR");
	DoorRR.HingeBoneName = TEXT("door_rr");
	DoorRR.Side = ETricityVehicleSide::Right;
	DoorRR.MaxOpenAngleDeg = 65.0f;
	DoorRR.ExteriorHandleSocket = TEXT("DoorHandle_Out_RR");
	DoorRR.InteriorHandleSocket = TEXT("DoorHandle_In_RR");
	DoorRR.FallbackExteriorHandleLocal = FTransform(FVector(-82.0, 94.0, 80.0));
	DoorRR.FallbackInteriorHandleLocal = FTransform(FVector(-76.0, 82.0, 74.0));
	Profile->Doors.Add(DoorRR);

	FTricityDoorConfig DoorRL;
	DoorRL.DoorId = TEXT("RL");
	DoorRL.HingeBoneName = TEXT("door_rl");
	DoorRL.Side = ETricityVehicleSide::Left;
	DoorRL.MaxOpenAngleDeg = 65.0f;
	DoorRL.ExteriorHandleSocket = TEXT("DoorHandle_Out_RL");
	DoorRL.InteriorHandleSocket = TEXT("DoorHandle_In_RL");
	DoorRL.FallbackExteriorHandleLocal = FTransform(FVector(-82.0, -94.0, 80.0));
	DoorRL.FallbackInteriorHandleLocal = FTransform(FVector(-76.0, -82.0, 74.0));
	Profile->Doors.Add(DoorRL);

	// Rear Passenger Seats RR (index 2) & RL (index 3)
	FTricitySeatDefinition RearRight;
	RearRight.SeatId = TEXT("RR");
	RearRight.Role = ETricitySeatRole::RearPassenger;
	RearRight.Side = ETricityVehicleSide::Right;
	RearRight.DoorId = TEXT("RR");
	RearRight.PairedShuffleSeatId = TEXT("RL");
	RearRight.ApproachSocket = TEXT("DoorApproach_RR");
	RearRight.SeatSocket = TEXT("Seat_RR");
	RearRight.ExitSocket = TEXT("DoorExit_RR");
	RearRight.FallbackApproachLocal = FTransform(FRotator(0.0, -90.0, 0.0), FVector(-74.0, 142.0, 0.0));
	RearRight.FallbackSeatLocal = FTransform(FRotator::ZeroRotator, FVector(-74.0, 42.0, 44.0));
	RearRight.FallbackExitLocal = FTransform(FRotator::ZeroRotator, FVector(-74.0, 152.0, 0.0));
	RearRight.bMirrorMontages = true;
	RearRight.bUsesSteeringWheelIK = false;
	Profile->Seats.Add(RearRight);

	FTricitySeatDefinition RearLeft;
	RearLeft.SeatId = TEXT("RL");
	RearLeft.Role = ETricitySeatRole::RearPassenger;
	RearLeft.Side = ETricityVehicleSide::Left;
	RearLeft.DoorId = TEXT("RL");
	RearLeft.PairedShuffleSeatId = TEXT("RR");
	RearLeft.ApproachSocket = TEXT("DoorApproach_RL");
	RearLeft.SeatSocket = TEXT("Seat_RL");
	RearLeft.ExitSocket = TEXT("DoorExit_RL");
	RearLeft.FallbackApproachLocal = FTransform(FRotator(0.0, 90.0, 0.0), FVector(-74.0, -142.0, 0.0));
	RearLeft.FallbackSeatLocal = FTransform(FRotator::ZeroRotator, FVector(-74.0, -42.0, 44.0));
	RearLeft.FallbackExitLocal = FTransform(FRotator::ZeroRotator, FVector(-74.0, -152.0, 0.0));
	RearLeft.bMirrorMontages = false;
	RearLeft.bUsesSteeringWheelIK = false;
	Profile->Seats.Add(RearLeft);

	return Profile;
}

UTricityVehicleSeatProfile* UTricityVehicleSeatProfile::CreateDefaultLHDProfile(UObject* Outer)
{
	UObject* SafeOuter = Outer ? Outer : GetTransientPackage();
	UTricityVehicleSeatProfile* Profile = CreateDefaultRHDProfile(SafeOuter);
	Profile->Handedness = ETricityDriveHandedness::LeftHandDrive;
	Profile->FallbackSteeringCenterLocal = FTransform(FRotator::ZeroRotator, FVector(32.0, -42.0, 82.0));

	// Swap Driver to FL (-Y) and Passenger to FR (+Y)
	for (FTricitySeatDefinition& Seat : Profile->Seats)
	{
		if (Seat.SeatId == TEXT("FL"))
		{
			Seat.Role = ETricitySeatRole::Driver;
			Seat.bUsesSteeringWheelIK = true;
			Seat.bMirrorMontages = false;
		}
		else if (Seat.SeatId == TEXT("FR"))
		{
			Seat.Role = ETricitySeatRole::FrontPassenger;
			Seat.bUsesSteeringWheelIK = false;
			Seat.bMirrorMontages = true;
		}
	}

	// Ensure Driver stays at index 0 for deterministic convention
	Profile->Seats.Swap(0, 1);
	return Profile;
}
