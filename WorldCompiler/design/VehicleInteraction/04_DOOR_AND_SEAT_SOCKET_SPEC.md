# 04 — Vehicle Door, Bone & Seat Socket Specification

This document defines the **canonical skeletal bone hierarchy, socket contract, door hinge kinematics, and `UTricityVehicleSeatProfile` DataAsset** so any vehicle (City Sample sedans/vans/trucks, future Indian RHD cars, or temporary `SportsCar_Pawn` test harnesses) plugs directly into `UTricityVehicleInteractionComponent`.

---

## 1. Vehicle Coordinate Convention — **VERIFIED**

Verified against `SKM_SportsCar` (`Phys_Wheel_FL = (+135, -90, +25)`, `Phys_Wheel_FR = (+135, +90, +25)`):
- **`+X`** = Vehicle Forward (hood / front bumper)
- **`+Y`** = Vehicle Right (**Driver side in Indian Right-Hand Drive / Tricity**)
- **`-Y`** = Vehicle Left (**Driver side in US/EU Left-Hand Drive / City Sample default**)
- **`+Z`** = Vehicle Up (roof)
- **Units:** Unreal centimetres (`100 uu = 1 m`)

---

## 2. Canonical Vehicle Bone Contract

Any production animated vehicle imported for Tricity (City Sample Vehicles adapted or custom Indian RHD meshes) should map its rig bones to these logical roles inside `UTricityVehicleSeatProfile` (so even if an imported rig uses different raw bone names like `Door_Front_L` vs `door_fl`, the DataAsset maps them with zero re-rigging!).

### 2.1 Recommended Canonical Bone Names
| Logical Bone Role | Canonical Name | Parent Bone | Rotation Axis (Local) | Typical Open Angle |
|---|---|---|---|---:|
| Chassis Root | `Root` | `None` | — | — |
| Chaos Wheels | `Phys_Wheel_FL/FR/BL/BR` | `Root` | Pitch (spin), Yaw (steer) | — |
| Front-Left Door Hinge | `door_fl` | `Root` | Local **Z (Yaw)** | `-65°` (swings outward toward `-Y`) |
| Front-Right Door Hinge | `door_fr` | `Root` | Local **Z (Yaw)** | `+65°` (swings outward toward `+Y`) |
| Rear-Left Door Hinge | `door_rl` | `Root` | Local **Z (Yaw)** | `-65°` (or `-Y/+X` slide for vans) |
| Rear-Right Door Hinge | `door_rr` | `Root` | Local **Z (Yaw)** | `+65°` |
| Steering Wheel Column | `steering_wheel` | `Root` | Local **X (Roll)** along column axis | `±450°` (or `±180°` visual clamp) |
| Gear Shifter (Optional) | `gear_shifter` | `Root` | Local Pitch/Roll | `±12°` |
| Exterior Door Handles (Optional) | `handle_fl/fr/rl/rr` | `door_fl/fr/rl/rr` | Local Z pull | `0° -> 18°` |

> **Rigging Rule for Door Hinges:** Hinge pivot **must** sit at the A-pillar (front doors) or B-pillar (rear doors) outer seam, with `Local +Z` pointing along the hinge pin so a pure Yaw rotation swings the door cleanly outward without clipping the front fender!

---

## 3. Canonical Socket Naming Specification

Every seat uses **7 standardized sockets** on the Vehicle `USkeletalMeshComponent` (or fallback local `FTransform` overrides in `UTricityVehicleSeatProfile` when a mesh lacks sockets, such as `SportsCar_Pawn`):

| Socket Pattern | Attached Bone | Exact Purpose | Orientation Rule |
|---|---|---|---|
| `DoorApproach_<ID>` | `Root` | Initial Motion Warping target outside closed door (`~95–110 cm` laterally from vehicle centerline, grounded Z projected onto road) | `+X` facing **inward** toward door (`Yaw = +90°` on `-Y` left door, `Yaw = -90°` on `+Y` right door) |
| `DoorHandle_Out_<ID>` | `door_<id>` *(or `Root`)* | Exterior Hand IK target during door-open reach (`UAnimNotifyState_TricityVehicleHandIK`) | `+X` palm forward into handle, `+Z` up |
| `DoorHandle_In_<ID>` | `door_<id>` *(or `Root`)* | Interior pull-handle Hand IK target while closing door from inside or pushing door open to exit | `+X` palm grip axis |
| `Seat_<ID>` | `Root` | Final seated character attachment socket (pelvis/root alignment target for `Warp_DoorToSeat` and seated driving pose) | `+X` facing vehicle forward (`Yaw = 0°`), `Z` at seat cushion surface minus character seated root-to-pelvis delta |
| `DoorExit_<ID>` | `Root` | Grounded exit target outside open door (`~115–130 cm` laterally from centerline); swept for obstacles before allowing exit | `+X` facing vehicle forward or outward matching exit montage end pose |
| `SteeringHand_L` | `steering_wheel` | Left-hand Two-Bone / Control Rig IK target (`10 o'clock` position on wheel rim, moves automatically as `steering_wheel` rotates!) | Matches `hand_l` bone axis (`+X` toward fingers, `+Y` palm inward) |
| `SteeringHand_R` | `steering_wheel` | Right-hand IK target (`2 o'clock` position on wheel rim) | Matches `hand_r` bone axis |
| `Camera_Interior_<ID>` | `Root` | Optional first-person / dashboard eye-level camera socket per seat | `+X` forward through windshield |

Where `<ID>` is one of: `FL` (Front-Left), `FR` (Front-Right), `RL` (Rear-Left), `RR` (Rear-Right), `C` (Center/Rear Bench).

---

## 4. Left-Hand Drive (LHD) vs Right-Hand Drive (RHD) Configuration

Tricity (Mohali, Chandigarh, Panchkula — India) drives on the **left side of the road** with **Right-Hand Drive (RHD)** vehicles. Epic's free City Sample Vehicles are **Left-Hand Drive (LHD)**.

Our `UTricityVehicleSeatProfile` DataAsset handles BOTH cleanly with zero C++ branching:

| Property | RHD Profile (Indian Tricity Default) | LHD Profile (City Sample Stock Car) |
|---|---|---|
| `DriveHandedness` | `ETricityDriveHandedness::RightHandDrive` | `ETricityDriveHandedness::LeftHandDrive` |
| Driver Seat (`SeatIndex = 0`) | `SeatId = FR`, `Side = Right (+Y)` | `SeatId = FL`, `Side = Left (-Y)` |
| Front Passenger (`SeatIndex = 1`) | `SeatId = FL`, `Side = Left (-Y)` | `SeatId = FR`, `Side = Right (+Y)` |
| Rear Seats (`2, 3`) | `RL (-Y)`, `RR (+Y)` | `RL (-Y)`, `RR (+Y)` |
| Door Open Yaw Sign | `+65°` for `FR`/`RR`, `-65°` for `FL`/`RL` | Same (always opens outward away from cabin!) |
| Steering Wheel Offset | `Y = +38..+42 cm` | `Y = -38..-42 cm` |
| Entry/Exit Montage Mirroring | `FR` Driver: **Mirrored** (`UMirrorDataTable`) if source anim is LHD; `FL` Passenger: **Unmirrored** | `FL` Driver: **Unmirrored**; `FR` Passenger: **Mirrored** |
| Gear Shift Hand | **Left hand (`hand_l`)** releases wheel momentarily | **Right hand (`hand_r`)** releases wheel momentarily |

---

## 5. C++ DataAsset Schema (`UTricityVehicleSeatProfile`)

```cpp
UENUM(BlueprintType)
enum class ETricitySeatRole : uint8
{
    Driver,
    FrontPassenger,
    RearPassenger
};

UENUM(BlueprintType)
enum class ETricityVehicleSide : uint8
{
    Left,   // -Y
    Right,  // +Y
    Rear    // -X (van/ambulance rear doors)
};

UENUM(BlueprintType)
enum class ETricityDriveHandedness : uint8
{
    RightHandDrive, // India / Tricity
    LeftHandDrive   // US / City Sample default
};

USTRUCT(BlueprintType)
struct FTricityDoorConfig
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName DoorId = TEXT("FR");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName HingeBoneName = TEXT("door_fr");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityVehicleSide Side = ETricityVehicleSide::Right;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ClosedAngleDeg = 0.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxOpenAngleDeg = 65.0f; // signed by Side in AnimBP
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float DoorLengthCm = 105.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float DoorHeightCm = 80.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UCurveFloat> OpenSwingCurve = nullptr;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UCurveFloat> CloseSwingCurve = nullptr;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ExteriorHandleSocket = TEXT("DoorHandle_Out_FR");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName InteriorHandleSocket = TEXT("DoorHandle_In_FR");
};

USTRUCT(BlueprintType)
struct FTricitySeatDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SeatId = TEXT("FR");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricitySeatRole Role = ETricitySeatRole::Driver;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityVehicleSide Side = ETricityVehicleSide::Right;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName DoorId = TEXT("FR");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName PairedShuffleSeatId = TEXT("FL"); // slide-across fallback if door blocked

    // Socket names (with fallback component-space transforms for socketless test rigs like SportsCar_Pawn)
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ApproachSocket = TEXT("DoorApproach_FR");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SeatSocket = TEXT("Seat_FR");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ExitSocket = TEXT("DoorExit_FR");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform FallbackApproachTransform;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform FallbackSeatTransform;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform FallbackExitTransform;

    // Animation Set (UE5 SK_Mannequin shared by Manny & Quinn)
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> EnterMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> ExitMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> ShuffleAcrossMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> SeatedIdleAnim;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bMirrorMontages = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bUsesSteeringWheelIK = true;
};

UCLASS(BlueprintType)
class AMITYHORROR_API UTricityVehicleSeatProfile : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityDriveHandedness Handedness = ETricityDriveHandedness::RightHandDrive;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SteeringWheelBoneName = TEXT("steering_wheel");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SteeringHandLeftSocket = TEXT("SteeringHand_L");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SteeringHandRightSocket = TEXT("SteeringHand_R");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxSteeringWheelVisualAngleDeg = 420.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxEntrySpeedCmPerSec = 180.0f;  // ~6.5 km/h
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxSafeExitSpeedCmPerSec = 250.0f; // ~9 km/h
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTricityDoorConfig> Doors;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTricitySeatDefinition> Seats;
};
```

---

## 6. Door Swing & Blocked-Space Clearance Geometry — **INFERRED**

### 6.1 Door Swing Clearance Check
Before opening door `D` (`DoorLengthCm = 105`, `MaxOpenAngleDeg = 65°`):
1. Run a **capsule/box sweep** along the door swing arc from `15°` to `60°` (ignoring the vehicle itself and the entering character) using `ECC_WorldStatic | ECC_WorldDynamic | ECC_Vehicle`.
2. Compute `AvailableOpenAngleDeg`:
   - If `AvailableOpenAngleDeg >= 45°`: normal entry/exit proceeds (door clamps softly to `AvailableOpenAngleDeg - 4°` so it never clips into an adjacent parked car or Sector 82A wall!).
   - If `AvailableOpenAngleDeg < 45°`: door is marked **Blocked**.
     - On **Entry**: prompt or auto-route character to `PairedShuffleSeatId`'s door (enter opposite door and slide across cabin) if that door is clear and unoccupied.
     - On **Exit**: check `PairedShuffleSeatId` door -> check rear doors -> fallback to emergency roof/safe-lane eject (like City Sample's `TeleportPawnToSafePlace`).

### 6.2 Exit Ground & Capsule Validation
Before committing to `OpeningDoorForExit`:
1. Transform `DoorExit_<ID>` to world space, then cast a **vertical line trace** (`+120 cm` to `-180 cm` Z) to find ground height (handles Mohali curbs, slopes, and uneven shoulders).
2. Perform `World->OverlapAnyTestByChannel` with a **standing character capsule** (`Radius = 38 cm`, `HalfHeight = 90 cm`, matching `BP_ThirdPersonCharacter`'s `CollisionCylinder`) centered at `GroundZ + 92 cm`.
3. Reject exit if the capsule overlaps solid geometry, deep water (Sukhna Lake), or steep slope (`Normal.Z < 0.65`, i.e., `> 49°`).

---

## 7. Fallback Socket Coordinates for `SportsCar_Pawn` (Phase-A Test Harness Only) — **INFERRED**

Derived directly from verified `SKM_SportsCar` bounds (`470.85 × 228.16 × 135.22 cm`, `FL = (+135, -90, 25)`, `BL = (-129.2, -90, 26.5)`):

| Virtual Socket | RHD (`FR` Driver) `(X, Y, Z) cm` | LHD (`FL` Driver) `(X, Y, Z) cm` | Notes |
|---|---|---|---|
| `DoorApproach` | `(-5, +145, 0)` (Yaw `-90°`) | `(-5, -145, 0)` (Yaw `+90°`) | `31 cm` clear of half-width `114 cm` |
| `DoorHandle_Out` | `(-30, +104, 78)` | `(-30, -104, 78)` | Beltline height on `135 cm` coupe |
| `Seat` | `(-15, +42, 36)` (Yaw `0°`) | `(-15, -42, 36)` (Yaw `0°`) | Low sports-coupe bucket cushion |
| `DoorExit` | `(-10, +155, 0)` (Yaw `0°`) | `(-10, -155, 0)` (Yaw `0°`) | Clear of open door arc |
| `SteeringWheel` | `(+32, +42, 82)` | `(+32, -42, 82)` | Virtual IK target for Phase-A testing |

> These fallback transforms live **only** in `DA_SeatProfile_SportsCar_RHD` / `DA_SeatProfile_SportsCar_LHD` DataAssets — **zero edits to `SKM_SportsCar`**.
