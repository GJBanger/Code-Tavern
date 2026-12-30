#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TavernScriptParser.h"
#include "../World/RobotControl.h"
#include "TavernScriptComponent.generated.h"

UENUM(BlueprintType)
enum class ETavernScriptState : uint8 { Idle, Running, Stopped, Completed, Error };

USTRUCT(BlueprintType)
struct CODETAVERN_API FTavernScriptResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Script")
    ETavernScriptState State = ETavernScriptState::Idle;
    // One-based active/error line; zero when no line is active.
    UPROPERTY(BlueprintReadOnly, Category="Script")
    int32 Line = 0;
    UPROPERTY(BlueprintReadOnly, Category="Script")
    int32 CompletedCommands = 0;
    // Dispatched instructions, including conditions, jumps and failed attempts; waiting costs nothing.
    UPROPERTY(BlueprintReadOnly, Category="Script")
    int32 ExecutedInstructions = 0;
    UPROPERTY(BlueprintReadOnly, Category="Script")
    int32 CallDepth = 0;
    UPROPERTY(BlueprintReadOnly, Category="Script")
    FString Message;
};

/** Single script owner of an IRobotControl target. All calls are game-thread only. */
UCLASS(ClassGroup=(CodeTavern), meta=(BlueprintSpawnableComponent))
class CODETAVERN_API UTavernScriptComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UTavernScriptComponent();
    static constexpr int32 MaxCallDepth = 32;

    // Null target uses the component's owner. Running scripts reject a second Start unchanged.
    UFUNCTION(BlueprintCallable, Category="Tavern|Script")
    bool StartScript(const FString& Source, UObject* RobotTarget);
    UFUNCTION(BlueprintCallable, Category="Tavern|Script")
    void StopScript();
    UFUNCTION(BlueprintCallable, Category="Tavern|Script")
    void ResetScript();
    UFUNCTION(BlueprintPure, Category="Tavern|Script")
    FTavernScriptResult GetScriptResult() const { return Result; }

    UFUNCTION(BlueprintPure, Category="Tavern|Script")
    bool GetVariable(const FString& Name, double& Value) const { Value = 0; return Environment.Find(Name, Value); }

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tavern|Script", meta=(ClampMin="1", ClampMax="256"))
    int32 MaxOperationsPerTick = 16;
    // Snapshotted at StartScript; runtime clamp is enforced even for C++ callers.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tavern|Script", meta=(ClampMin="1", ClampMax="1000000"))
    int32 MaxInstructionsPerRun = 100000;
    // move(x,y) addresses the XY floor plane in world centimetres.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tavern|Script")
    double FloorZ = 0;

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    UFUNCTION()
    void HandleMoveFinished(ERobotMoveOutcome Outcome);
    void DetachTarget();
    void Fail(const FString& Message);
    void Complete();
    bool Evaluate(const FTavernExpression& Expression, double& Value, FString& Error) const;
    FTavernScriptEnvironment& CurrentEnvironment();
    bool IsValidJumpTarget(int32 Index) const;
    void ClearCallStack();

    struct FCallFrame
    {
        int32 FunctionIndex = INDEX_NONE;
        int32 ReturnInstruction = INDEX_NONE;
        FTavernScriptEnvironment Locals;
    };

    TArray<FTavernInstruction> Program;
    TArray<FTavernFunction> Functions;
    TArray<FCallFrame> CallStack;
    FTavernScriptEnvironment Environment;
    TWeakObjectPtr<UObject> Target;
    FTavernScriptResult Result;
    int32 NextInstruction = 0;
    int32 ActiveInstructionLimit = 100000;
    bool bWaitingForMove = false;
};
