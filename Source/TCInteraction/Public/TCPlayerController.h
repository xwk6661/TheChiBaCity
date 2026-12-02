// Copyright TheChiBaCity. All Rights Reserved.
// 玩家控制器：EnhancedInput 单通道 + Server RPC 意图入口（所有权威校验在 Server 侧）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TCCoreTypes.h"
#include "TCPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class ATCCharacterBase;
struct FInputActionValue;

UCLASS()
class TCINTERACTION_API ATCPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATCPlayerController();

	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void SetupInputComponent() override;

	virtual void OnPossess(APawn* InPawn) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "TC|Player")
	int32 PlayerIndex = 0;

	// ---- Server RPC：客户端只表达意图 ----
	UFUNCTION(Server, Reliable)
	void Server_RequestExploreMove(const FVector& Destination);

	UFUNCTION(Server, Reliable)
	void Server_SelectDialogueChoice(int32 ChoiceIndex);

	UFUNCTION(Server, Reliable)
	void Server_ContinueDialogue();

	UFUNCTION(Server, Reliable)
	void Server_SubmitCombatProposal(const FTCCombatActionProposal& Proposal);

	UFUNCTION(Server, Reliable)
	void Server_ExecuteAffordance(const FTCEntityId& TargetId, FName VerbId);

	UFUNCTION(Server, Reliable)
	void Server_EndTurn();

	UFUNCTION(Server, Reliable)
	void Server_SetCrouch(bool bCrouch);

	/** 单机调试入口：非战斗触发遭遇 / 战斗中攻击最近敌人 */
	UFUNCTION(Server, Reliable)
	void Server_DebugAction();

	/** Server -> Client：下发对话视图（发起者 + 观战队友） */
	UFUNCTION(Client, Reliable)
	void Client_UpdateDialogueView(const FTCDialogueClientView& View);

protected:
	void HandleDialogueViewUpdated(const FTCDialogueClientView& View);

	void EnsureInputAssets();

	bool ResolveControlledCharacter(ATCCharacterBase*& OutCharacter) const;

	void HandleClick();

	void HandleInteract();

	void HandleCrouch();

	void HandleEndTurn();

	void HandleDebugAction();

	/** 黑屏定位：打印 Pawn / ViewPoint / 相机组件状态 */
	void LogCameraDiagnostics();

	void HandleMoveForward(const FInputActionValue& Value);
	void HandleMoveBackward(const FInputActionValue& Value);
	void HandleMoveLeft(const FInputActionValue& Value);
	void HandleMoveRight(const FInputActionValue& Value);

	void ApplyMoveInput(float ForwardAxis, float RightAxis);

private:
	UPROPERTY()
	TObjectPtr<UInputMappingContext> DefaultContext;

	UPROPERTY()
	TObjectPtr<UInputAction> ClickAction;

	UPROPERTY()
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY()
	TObjectPtr<UInputAction> CrouchAction;

	UPROPERTY()
	TObjectPtr<UInputAction> EndTurnAction;

	UPROPERTY()
	TObjectPtr<UInputAction> DebugAction;

	UPROPERTY()
	TObjectPtr<UInputAction> ForwardAction;

	UPROPERTY()
	TObjectPtr<UInputAction> BackwardAction;

	UPROPERTY()
	TObjectPtr<UInputAction> LeftAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RightAction;
};
