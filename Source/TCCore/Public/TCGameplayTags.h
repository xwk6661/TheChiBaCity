// Copyright TheChiBaCity. All Rights Reserved.
// GameplayTags 唯一注册处：Config/DefaultGameplayTags.ini（声明） + 本文件的 Native 定义（代码访问）。
// 硬规：任何动态查询一律使用 FGameplayTag::RequestGameplayTag(Name, false)。

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

namespace TCTags
{
	namespace Ability
	{
		TCCORE_API extern FNativeGameplayTag Strength;
		TCCORE_API extern FNativeGameplayTag Dexterity;
		TCCORE_API extern FNativeGameplayTag Constitution;
		TCCORE_API extern FNativeGameplayTag Intelligence;
		TCCORE_API extern FNativeGameplayTag Wisdom;
		TCCORE_API extern FNativeGameplayTag Charisma;
	}

	namespace Skill
	{
		TCCORE_API extern FNativeGameplayTag Athletics;
		TCCORE_API extern FNativeGameplayTag Acrobatics;
		TCCORE_API extern FNativeGameplayTag SleightOfHand;
		TCCORE_API extern FNativeGameplayTag Stealth;
		TCCORE_API extern FNativeGameplayTag Arcana;
		TCCORE_API extern FNativeGameplayTag History;
		TCCORE_API extern FNativeGameplayTag Investigation;
		TCCORE_API extern FNativeGameplayTag Nature;
		TCCORE_API extern FNativeGameplayTag Religion;
		TCCORE_API extern FNativeGameplayTag AnimalHandling;
		TCCORE_API extern FNativeGameplayTag Insight;
		TCCORE_API extern FNativeGameplayTag Medicine;
		TCCORE_API extern FNativeGameplayTag Perception;
		TCCORE_API extern FNativeGameplayTag Survival;
		TCCORE_API extern FNativeGameplayTag Deception;
		TCCORE_API extern FNativeGameplayTag Intimidation;
		TCCORE_API extern FNativeGameplayTag Performance;
		TCCORE_API extern FNativeGameplayTag Persuasion;
	}

	namespace Action
	{
		TCCORE_API extern FNativeGameplayTag Attack;
		TCCORE_API extern FNativeGameplayTag Cast;
		TCCORE_API extern FNativeGameplayTag Dash;
		TCCORE_API extern FNativeGameplayTag Disengage;
		TCCORE_API extern FNativeGameplayTag Dodge;
		TCCORE_API extern FNativeGameplayTag Help;
		TCCORE_API extern FNativeGameplayTag Hide;
		TCCORE_API extern FNativeGameplayTag UseItem;
		TCCORE_API extern FNativeGameplayTag OpportunityAttack;
		TCCORE_API extern FNativeGameplayTag Move;
		TCCORE_API extern FNativeGameplayTag Interact;
	}

	namespace Damage
	{
		TCCORE_API extern FNativeGameplayTag Slashing;
		TCCORE_API extern FNativeGameplayTag Piercing;
		TCCORE_API extern FNativeGameplayTag Bludgeoning;
		TCCORE_API extern FNativeGameplayTag Fire;
		TCCORE_API extern FNativeGameplayTag Cold;
		TCCORE_API extern FNativeGameplayTag Lightning;
		TCCORE_API extern FNativeGameplayTag Acid;
		TCCORE_API extern FNativeGameplayTag Poison;
		TCCORE_API extern FNativeGameplayTag Thunder;
		TCCORE_API extern FNativeGameplayTag Necrotic;
		TCCORE_API extern FNativeGameplayTag Radiant;
		TCCORE_API extern FNativeGameplayTag Force;
		TCCORE_API extern FNativeGameplayTag Psychic;
	}

	namespace State
	{
		TCCORE_API extern FNativeGameplayTag Prone;
		TCCORE_API extern FNativeGameplayTag Poisoned;
		TCCORE_API extern FNativeGameplayTag Unconscious;
		TCCORE_API extern FNativeGameplayTag Surprised;
		TCCORE_API extern FNativeGameplayTag Blinded;
		TCCORE_API extern FNativeGameplayTag Charmed;
		TCCORE_API extern FNativeGameplayTag Frightened;
		TCCORE_API extern FNativeGameplayTag Grappled;
		TCCORE_API extern FNativeGameplayTag Incapacitated;
		TCCORE_API extern FNativeGameplayTag Paralyzed;
		TCCORE_API extern FNativeGameplayTag Restrained;
		TCCORE_API extern FNativeGameplayTag Stunned;
		TCCORE_API extern FNativeGameplayTag Exhaustion;
		TCCORE_API extern FNativeGameplayTag Invisible;
		TCCORE_API extern FNativeGameplayTag Concentration;
		TCCORE_API extern FNativeGameplayTag Dead;
		TCCORE_API extern FNativeGameplayTag Bless;
		TCCORE_API extern FNativeGameplayTag Burning;
		TCCORE_API extern FNativeGameplayTag Dodging;
		TCCORE_API extern FNativeGameplayTag Disengaged;
	}

	namespace Combat
	{
		TCCORE_API extern FNativeGameplayTag Ranged;
		TCCORE_API extern FNativeGameplayTag HighGround;
	}

	namespace Data
	{
		TCCORE_API extern FNativeGameplayTag Damage;
		TCCORE_API extern FNativeGameplayTag Healing;
	}

	namespace Resource
	{
		TCCORE_API extern FNativeGameplayTag Action;
		TCCORE_API extern FNativeGameplayTag BonusAction;
		TCCORE_API extern FNativeGameplayTag Reaction;
		TCCORE_API extern FNativeGameplayTag Movement;
		TCCORE_API extern FNativeGameplayTag SpellSlot1;
		TCCORE_API extern FNativeGameplayTag SpellSlot2;
		TCCORE_API extern FNativeGameplayTag SpellSlot3;
	}

	namespace Check
	{
		TCCORE_API extern FNativeGameplayTag White;
		TCCORE_API extern FNativeGameplayTag Red;
	}

	namespace Background
	{
		TCCORE_API extern FNativeGameplayTag Urchin;
		TCCORE_API extern FNativeGameplayTag Sage;
		TCCORE_API extern FNativeGameplayTag Soldier;
		TCCORE_API extern FNativeGameplayTag Noble;
		TCCORE_API extern FNativeGameplayTag Criminal;
		TCCORE_API extern FNativeGameplayTag Acolyte;
	}

	namespace Persona
	{
		TCCORE_API extern FNativeGameplayTag Honest;
		TCCORE_API extern FNativeGameplayTag Ruthless;
		TCCORE_API extern FNativeGameplayTag Compassionate;
		TCCORE_API extern FNativeGameplayTag Curious;
		TCCORE_API extern FNativeGameplayTag Suspicious;
	}

	namespace Alert
	{
		TCCORE_API extern FNativeGameplayTag Calm;
		TCCORE_API extern FNativeGameplayTag Suspicious;
		TCCORE_API extern FNativeGameplayTag Hostile;
	}

	namespace WorldEvent
	{
		TCCORE_API extern FNativeGameplayTag CombatStarted;
		TCCORE_API extern FNativeGameplayTag CombatEnded;
		TCCORE_API extern FNativeGameplayTag CheckPassed;
		TCCORE_API extern FNativeGameplayTag CheckFailed;
		TCCORE_API extern FNativeGameplayTag EntityDied;
		TCCORE_API extern FNativeGameplayTag ItemMoved;
		TCCORE_API extern FNativeGameplayTag QuestAdvanced;
		TCCORE_API extern FNativeGameplayTag DoorUnlocked;

		/** 战斗动作声明：PayloadName = AbilityId，PayloadInt = 消耗后的剩余行动点（便于战况日志） */
		TCCORE_API extern FNativeGameplayTag CombatAction;

		/** 状态挂载/解除：PayloadName = 状态 Id，PayloadInt = 1 挂载 / 0 解除 */
		TCCORE_API extern FNativeGameplayTag StatusChanged;

		/** 关卡 / 垂直切片完成：PayloadName = ExitId（服务端一次性发出，驱动结算界面与自动存档） */
		TCCORE_API extern FNativeGameplayTag LevelCompleted;

		/** 读档完成：所有分片回灌之后发出，UI / 相机 / 跟随等派生状态据此重建 */
		TCCORE_API extern FNativeGameplayTag SaveLoaded;

		/** 角色升级：PayloadInt = 新等级（小队共享经验，全队同时升级） */
		TCCORE_API extern FNativeGameplayTag LevelUp;

		/** 短休完成：PayloadInt = 全队恢复的生命总值 */
		TCCORE_API extern FNativeGameplayTag ShortRest;

		/** 长休完成：PayloadInt = 全队恢复的生命总值（并重置短休次数） */
		TCCORE_API extern FNativeGameplayTag LongRest;
	}

	namespace Cue
	{
		TCCORE_API extern FNativeGameplayTag CombatHit;
		TCCORE_API extern FNativeGameplayTag CombatMiss;
		TCCORE_API extern FNativeGameplayTag CombatHeal;
		TCCORE_API extern FNativeGameplayTag StatusApplied;
	}

	namespace Faction
	{
		TCCORE_API extern FNativeGameplayTag Player;
		TCCORE_API extern FNativeGameplayTag Guard;
		TCCORE_API extern FNativeGameplayTag Neutral;
		TCCORE_API extern FNativeGameplayTag Hostile;
	}
}
