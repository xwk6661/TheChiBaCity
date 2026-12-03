// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPlayerPawnSuite.h"
#include "TCPlayerController.h"
#include "TCPartyCharacter.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCGridSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"

bool UTCPlayerPawnSuite::IsSyntheticPartyId(const FString& IdString)
{
	if (!IdString.StartsWith(TEXT("Party_P")))
	{
		return false;
	}

	const FString Suffix = IdString.RightChop(7);
	if (Suffix.IsEmpty())
	{
		return false;
	}

	for (const TCHAR Ch : Suffix)
	{
		if (!FChar::IsDigit(Ch))
		{
			return false;
		}
	}

	return true;
}

bool UTCPlayerPawnSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	TArray<FString> Failures;
	auto Check = [&Failures](bool bCondition, const FString& Label)
	{
		if (!bCondition)
		{
			Failures.Add(Label);
		}
	};

	APlayerController* PC = World->GetFirstPlayerController();
	Check(PC != nullptr, TEXT("无玩家控制器"));
	if (!PC)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	ATCPlayerController* TCPC = Cast<ATCPlayerController>(PC);
	Check(TCPC != nullptr, TEXT("玩家控制器不是 ATCPlayerController"));

	ATCPartyCharacter* Party = Cast<ATCPartyCharacter>(PC->GetPawn());
	Check(Party != nullptr, TEXT("玩家 Pawn 不是 ATCPartyCharacter（静态小队角色接管失败）"));

	if (!Party)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	// 1) 身份：EntityId 必须有效，且不能是接管失败时的合成兜底 ID
	const FString EntityIdString = Party->GetEntityId().ToString();
	Check(Party->GetEntityId().IsValid(), TEXT("玩家 Pawn 的 EntityId 为空（攻击/对话/遭遇将全部失效）"));
	Check(!IsSyntheticPartyId(EntityIdString),
		FString::Printf(TEXT("玩家 Pawn 使用合成兜底身份 %s（说明关卡静态小队角色未被接管）"), *EntityIdString));

	// 2) 注册表可查：战斗/对话/交互全靠 EntityId 反查
	if (UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
	{
		Check(Registry->FindCharacter(Party->GetEntityId()) == Party,
			FString::Printf(TEXT("注册表中查不到玩家 Pawn（%s）"), *EntityIdString));
	}
	else
	{
		Failures.Add(TEXT("角色注册表子系统缺失"));
	}

	// 3) 操控归属一致
	if (TCPC)
	{
		Check(Party->GetAssignedPlayerIndex() == TCPC->PlayerIndex,
			FString::Printf(TEXT("操控归属不一致：Pawn=%d，PC=%d"),
				Party->GetAssignedPlayerIndex(), TCPC->PlayerIndex));
	}

	// 4) 反向：关卡内不允许存在空身份的其它小队角色（防"幽灵占位缸"）
	int32 InvalidPartyCount = 0;
	for (TActorIterator<ATCPartyCharacter> It(World); It; ++It)
	{
		if (IsValid(*It) && !It->GetEntityId().IsValid())
		{
			++InvalidPartyCount;
		}
	}
	Check(InvalidPartyCount == 0,
		FString::Printf(TEXT("存在 %d 个空 EntityId 的小队角色（检查 AutoPossessAI / 接管逻辑）"), InvalidPartyCount));

	// 5) 潜行：NavAgent 必须允许蹲伏，且 Crouch() 的意图能落到移动组件
	//    注：UE 5.6 的 ACharacter::Crouch() 只置 bWantsToCrouch，真正的 bIsCrouched 由移动组件在
	//    下一帧物理更新时置位，无头单帧回归无法等到，故断言 bWantsToCrouch 而非 bIsCrouched。
	UCharacterMovementComponent* Movement = Party->GetCharacterMovement();
	Check(Movement != nullptr, TEXT("小队角色缺少 CharacterMovement"));
	if (Movement)
	{
		Check(Movement->CanEverCrouch(), TEXT("潜行不可用：NavAgentProperties.bCanCrouch 未开启"));

		Party->Crouch();
		Check(Movement->bWantsToCrouch, TEXT("调用 Crouch() 后 bWantsToCrouch 仍为 false（潜行意图未生效）"));
		Party->UnCrouch();
		Check(!Movement->bWantsToCrouch, TEXT("调用 UnCrouch() 后 bWantsToCrouch 仍为 true"));
	}

	// 6) 端到端：以玩家身份触发遭遇，必须真正进入战斗
	//    2026-12-03 的 P0 失败模式即"发起者 EntityId 为空 -> 找不到遭遇发起者 -> 直接退出"
	if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		if (!TurnManager->IsInCombat())
		{
			TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), Party->GetEntityId(), false);
			Check(TurnManager->IsInCombat(), TEXT("以玩家身份触发遭遇后未进入战斗（遭遇发起者解析失败）"));
			Check(TurnManager->IsEntityInCombat(Party->GetEntityId()), TEXT("玩家未被纳入战斗参战者列表"));

			// 吸格精度：每个参战者的脚底必须落在所属格中心（XY 误差 <= 5cm，Z 误差 <= 3cm）
			// 历史问题：蹲伏半高换算 + 提前 2cm 进下一段会让角色偏离格心
			if (TurnManager->IsInCombat())
			{
				if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
				{
					int32 OffCenterCount = 0;
					FString WorstDetail;
					float WorstOffset = 0.f;

					for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
					{
						AActor* Unit = nullptr;
						if (UTCCharacterRegistrySubsystem* Reg = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
						{
							Unit = Reg->FindCharacter(Entry.EntityId);
						}
						if (!Unit)
						{
							continue;
						}

						float HalfHeight = 96.f;
						if (const ACharacter* UnitChar = Cast<ACharacter>(Unit))
						{
							HalfHeight = UnitChar->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
						}

						const FVector Foot = Unit->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
						const FTCCellCoord Cell = Grid->WorldToCell(Foot);
						if (!Cell.IsValid())
						{
							++OffCenterCount;
							WorstDetail = FString::Printf(TEXT("%s 不在网格内"), *Entry.EntityId.ToString());
							continue;
						}

						const FVector CellCenter = Grid->CellToWorld(Cell);
						const float XYOffset = FVector::Dist2D(Foot, CellCenter);
						const float ZOffset = FMath::Abs(Foot.Z - CellCenter.Z);

						if (XYOffset > WorstOffset)
						{
							WorstOffset = XYOffset;
							WorstDetail = FString::Printf(TEXT("%s 偏离格心 %.1fcm（Z 差 %.1fcm）"),
								*Entry.EntityId.ToString(), XYOffset, ZOffset);
						}

						if (XYOffset > 5.f || ZOffset > 3.f)
						{
							++OffCenterCount;
						}
					}

					Check(OffCenterCount == 0,
						FString::Printf(TEXT("吸格未落在格心：%d 人越界，最差 %s"), OffCenterCount, *WorstDetail));
				}
			}

			if (TurnManager->IsInCombat())
			{
				TurnManager->EndCombat();
				Check(!TurnManager->IsInCombat(), TEXT("EndCombat 后仍处于战斗状态"));
			}
		}
	}
	else
	{
		Failures.Add(TEXT("回合机子系统缺失"));
	}

	if (Failures.Num() == 0)
	{
		OutDetails = FString::Printf(TEXT("玩家 Pawn=%s 已接管并注册；操控归属一致；潜行可用；玩家触发遭遇可正常进战"),
			*EntityIdString);
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
