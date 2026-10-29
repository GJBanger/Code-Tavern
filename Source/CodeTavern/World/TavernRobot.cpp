#include "TavernRobot.h"
#include "RobotAIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "UObject/ConstructorHelpers.h"

ATavernRobot::ATavernRobot()
{
    PrimaryActorTick.bCanEverTick = false;
    AIControllerClass = ARobotAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    AutoPossessPlayer = EAutoReceiveInput::Disabled;
    GetCapsuleComponent()->InitCapsuleSize(34.f, 50.f);
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->MaxWalkSpeed = 250.f;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(GetRootComponent());
    Body->SetStaticMesh(Sphere.Object);
    Body->SetRelativeScale3D(FVector(0.6f, 0.6f, 0.7f));
    Eye = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Eye"));
    Eye->SetupAttachment(GetRootComponent());
    Eye->SetStaticMesh(Sphere.Object);
    Eye->SetRelativeLocation(FVector(18.f, 0.f, 30.f));
    Eye->SetRelativeScale3D(FVector(0.22f));
    for (UStaticMeshComponent* Visual : {Body.Get(), Eye.Get()})
    {
        Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Visual->SetCanEverAffectNavigation(false);
    }
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(GetRootComponent());
    Camera->SetUsingAbsoluteRotation(true);
    Camera->SetRelativeLocation(FVector(0.f, 0.f, 1500.f));
    Camera->SetWorldRotation(FRotator(-90.f, 0.f, 0.f));
    Camera->ProjectionMode = ECameraProjectionMode::Orthographic;
    Camera->OrthoWidth = 2400.f;
}

ERobotMoveResult ATavernRobot::MoveToPoint(const FVector& Target)
{
    check(IsInGameThread());
    if (bMoving) return ERobotMoveResult::Busy;
    if (!FMath::IsFinite(Target.X) || !FMath::IsFinite(Target.Y) || !FMath::IsFinite(Target.Z))
        return ERobotMoveResult::InvalidTarget;
    ARobotAIController* AI = Cast<ARobotAIController>(GetController());
    if (!AI) return ERobotMoveResult::NoController;
    UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!Nav || !Nav->GetNavDataForProps(GetNavAgentPropertiesRef(), GetNavAgentLocation()))
        return ERobotMoveResult::NoNavigation;
    FNavLocation Goal;
    // Only a small floor-height correction is allowed; do not silently choose a distant target.
    if (!Nav->ProjectPointToNavigation(Target, Goal, FVector(25.f, 25.f, 50.f), &GetNavAgentPropertiesRef()))
        return ERobotMoveResult::Unreachable;

    FAIMoveRequest Request;
    Request.SetGoalLocation(Goal.Location);
    Request.SetAcceptanceRadius(5.f);
    Request.SetReachTestIncludesAgentRadius(false);
    Request.SetReachTestIncludesGoalRadius(false);
    Request.SetUsePathfinding(true);
    Request.SetAllowPartialPath(false);
    Request.SetProjectGoalLocation(false);
    const FPathFollowingRequestResult Result = AI->MoveTo(Request);
    if (Result.Code == EPathFollowingRequestResult::AlreadyAtGoal)
        return ERobotMoveResult::AlreadyAtGoal;
    if (Result.Code != EPathFollowingRequestResult::RequestSuccessful)
        return ERobotMoveResult::Unreachable;
    ActiveRequest = Result.MoveId;
    bMoving = true;
    return ERobotMoveResult::Started;
}

void ATavernRobot::StopRobot()
{
    check(IsInGameThread());
    // Clear state before cancellation: StopMovement can synchronously invoke completion.
    const bool bWasMoving = bMoving;
    bMoving = false;
    ActiveRequest = FAIRequestID::InvalidRequest;
    if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
    GetCharacterMovement()->StopMovementImmediately();
    if (bWasMoving) OnMoveFinished.Broadcast(ERobotMoveOutcome::Stopped);
}

void ATavernRobot::FinishMove(FAIRequestID RequestID, ERobotMoveOutcome Outcome)
{
    if (!bMoving || ActiveRequest != RequestID) return;
    bMoving = false;
    ActiveRequest = FAIRequestID::InvalidRequest;
    if (Outcome != ERobotMoveOutcome::Reached) GetCharacterMovement()->StopMovementImmediately();
    OnMoveFinished.Broadcast(Outcome);
}
