#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "../Script/TavernScriptComponent.h"
#include "TavernCodeEditorSession.generated.h"

USTRUCT(BlueprintType)
struct CODETAVERN_API FTavernCodeEditorView
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    FTavernScriptResult Result;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    FText StateText;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    FText DiagnosticText;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    bool bCanRun = false;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    bool bCanStop = false;
};

/** UI controller only. Owns neither robot nor interpreter; never parses or ticks a program. */
UCLASS(BlueprintType)
class CODETAVERN_API UTavernCodeEditorSession : public UObject
{
    GENERATED_BODY()
public:
    // Null RobotTarget means the script component owner, just like StartScript.
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    bool BindInterpreter(UTavernScriptComponent* Component, UObject* RobotTarget);
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    bool RunSource(const FString& Source);
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    void Stop();
    UFUNCTION(BlueprintPure, Category="Tavern|Code Editor")
    FTavernCodeEditorView GetView() const;
private:
    UObject* ResolveTarget() const;
    FString ConnectionError() const;
    TWeakObjectPtr<UTavernScriptComponent> Interpreter;
    TWeakObjectPtr<UObject> Target;
    bool bExplicitTarget = false;
    FString Notice;
};
