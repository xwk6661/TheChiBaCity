// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameplayTags.h"

namespace TCTags
{
	namespace Ability
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Strength, "Ability.Strength", "力量");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Dexterity, "Ability.Dexterity", "敏捷");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Constitution, "Ability.Constitution", "体质");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Intelligence, "Ability.Intelligence", "智力");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Wisdom, "Ability.Wisdom", "感知");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Charisma, "Ability.Charisma", "魅力");
	}

	namespace Skill
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Athletics, "Skill.Athletics", "运动 STR");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Acrobatics, "Skill.Acrobatics", "体操 DEX");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(SleightOfHand, "Skill.SleightOfHand", "巧手 DEX");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Stealth, "Skill.Stealth", "隐匿 DEX");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Arcana, "Skill.Arcana", "奥秘 INT");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(History, "Skill.History", "历史 INT");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Investigation, "Skill.Investigation", "调查 INT");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Nature, "Skill.Nature", "自然 INT");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Religion, "Skill.Religion", "宗教 INT");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(AnimalHandling, "Skill.AnimalHandling", "驯兽 WIS");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Insight, "Skill.Insight", "洞悉 WIS");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Medicine, "Skill.Medicine", "医药 WIS");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Perception, "Skill.Perception", "察觉 WIS");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Survival, "Skill.Survival", "生存 WIS");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Deception, "Skill.Deception", "欺瞒 CHA");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Intimidation, "Skill.Intimidation", "威吓 CHA");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Performance, "Skill.Performance", "表演 CHA");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Persuasion, "Skill.Persuasion", "游说 CHA");
	}

	namespace Action
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Attack, "Action.Attack", "攻击");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cast, "Action.Cast", "施法");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Dash, "Action.Dash", "疾走");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Disengage, "Action.Disengage", "撤离");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Dodge, "Action.Dodge", "回避");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Help, "Action.Help", "协助");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Hide, "Action.Hide", "隐匿");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(UseItem, "Action.UseItem", "使用物品");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(OpportunityAttack, "Action.OpportunityAttack", "借机攻击");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Move, "Action.Move", "沿格移动");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Interact, "Action.Interact", "多动词交互");
	}

	namespace Damage
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Slashing, "Damage.Slashing", "挥砍");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Piercing, "Damage.Piercing", "穿刺");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Bludgeoning, "Damage.Bludgeoning", "钝击");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Fire, "Damage.Fire", "火焰");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cold, "Damage.Cold", "寒冷");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Lightning, "Damage.Lightning", "闪电");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Acid, "Damage.Acid", "强酸");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Poison, "Damage.Poison", "毒素");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Thunder, "Damage.Thunder", "雷鸣");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Necrotic, "Damage.Necrotic", "黯蚀");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Radiant, "Damage.Radiant", "光耀");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Force, "Damage.Force", "力场");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Psychic, "Damage.Psychic", "心灵");
	}

	namespace State
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Prone, "State.Condition.Prone", "倒地");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Poisoned, "State.Condition.Poisoned", "中毒");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Unconscious, "State.Condition.Unconscious", "昏迷");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Surprised, "State.Condition.Surprised", "受惊");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Blinded, "State.Condition.Blinded", "目盲");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Charmed, "State.Condition.Charmed", "魅惑");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Frightened, "State.Condition.Frightened", "恐惧");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Grappled, "State.Condition.Grappled", "被擒");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Incapacitated, "State.Condition.Incapacitated", "失能");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Paralyzed, "State.Condition.Paralyzed", "麻痹");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Restrained, "State.Condition.Restrained", "束缚");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Stunned, "State.Condition.Stunned", "震慑");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Exhaustion, "State.Condition.Exhaustion", "力竭");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Invisible, "State.Condition.Invisible", "隐形");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Concentration, "State.Condition.Concentration", "专注");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Dead, "State.Condition.Dead", "死亡");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Bless, "State.Condition.Bless", "祝福术 +1d4");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Burning, "State.Condition.Burning", "燃烧");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Dodging, "State.Condition.Dodging", "回避姿态");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Disengaged, "State.Condition.Disengaged", "撤离姿态");
	}

	namespace Combat
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ranged, "Combat.Range.Ranged", "远程攻击倾向");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(HighGround, "Combat.Modifier.HighGround", "高地命中加值");
	}

	namespace Data
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Damage, "Data.Damage", "SetByCaller 伤害");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Healing, "Data.Healing", "SetByCaller 治疗");
	}

	namespace Resource
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action, "Combat.Resource.Action", "行动");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(BonusAction, "Combat.Resource.BonusAction", "附赠动作");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction, "Combat.Resource.Reaction", "反应");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Movement, "Combat.Resource.Movement", "移动预算");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpellSlot1, "Combat.Resource.SpellSlot1", "一环法术位");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpellSlot2, "Combat.Resource.SpellSlot2", "二环法术位");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(SpellSlot3, "Combat.Resource.SpellSlot3", "三环法术位");
	}

	namespace Check
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(White, "Check.White", "白色检定：失败可重试");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Red, "Check.Red", "红色检定：失败即分支代价");
	}

	namespace Background
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Urchin, "Background.Urchin", "街头孤儿");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Sage, "Background.Sage", "智者");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Soldier, "Background.Soldier", "士兵");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Noble, "Background.Noble", "贵族");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Criminal, "Background.Criminal", "罪犯");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Acolyte, "Background.Acolyte", "侍僧");
	}

	namespace Persona
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Honest, "Persona.Honest", "诚实声誉");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ruthless, "Persona.Ruthless", "冷酷声誉");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Compassionate, "Persona.Compassionate", "仁慈声誉");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Curious, "Persona.Curious", "好奇声誉");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Suspicious, "Persona.Suspicious", "多疑声誉");
	}

	namespace Alert
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Calm, "Alert.Calm", "平静");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Suspicious, "Alert.Suspicious", "可疑");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Hostile, "Alert.Hostile", "敌对");
	}

	namespace WorldEvent
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CombatStarted, "WorldEvent.CombatStarted", "进入战斗");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CombatEnded, "WorldEvent.CombatEnded", "脱离战斗");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CheckPassed, "WorldEvent.CheckPassed", "检定成功");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CheckFailed, "WorldEvent.CheckFailed", "检定失败");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(EntityDied, "WorldEvent.EntityDied", "实体死亡");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(ItemMoved, "WorldEvent.ItemMoved", "物品转移");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(QuestAdvanced, "WorldEvent.QuestAdvanced", "任务推进");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(DoorUnlocked, "WorldEvent.DoorUnlocked", "门禁解锁");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CombatAction, "WorldEvent.CombatAction", "战斗动作声明");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(StatusChanged, "WorldEvent.StatusChanged", "状态挂载/解除");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(LevelCompleted, "WorldEvent.LevelCompleted", "关卡/切片完成（PayloadName = ExitId）");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(SaveLoaded, "WorldEvent.SaveLoaded", "读档完成");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(LevelUp, "WorldEvent.LevelUp", "角色升级（PayloadInt = 新等级）");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(ShortRest, "WorldEvent.ShortRest", "短休完成（PayloadInt = 恢复生命）");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(LongRest, "WorldEvent.LongRest", "长休完成（PayloadInt = 恢复生命）");
	}

	namespace Cue
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CombatHit, "GameplayCue.Combat.Hit", "命中表现");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CombatMiss, "GameplayCue.Combat.Miss", "未命中表现");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(CombatHeal, "GameplayCue.Combat.Heal", "治疗表现");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(StatusApplied, "GameplayCue.Status.Applied", "状态挂载表现");
	}

	namespace Faction
	{
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player, "Faction.Player", "玩家阵营");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Guard, "Faction.Guard", "守卫阵营");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Neutral, "Faction.Neutral", "中立阵营");
		UE_DEFINE_GAMEPLAY_TAG_COMMENT(Hostile, "Faction.Hostile", "敌对阵营");
	}
}
