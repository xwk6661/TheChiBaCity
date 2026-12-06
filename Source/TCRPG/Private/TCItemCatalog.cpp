// Copyright TheChiBaCity. All Rights Reserved.

#include "TCItemCatalog.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCDnDRuleLibrary.h"
#include "TCGameplayTags.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "GameFramework/Actor.h"

namespace
{
	FTCItemDef MakeWeapon(FName Id, const TCHAR* Name, const TCHAR* Badge, const TCHAR* Desc,
		float Weight, int32 Value, int32 Count, int32 Sides, FGameplayTag DmgTag, int32 Range, bool bFinesse, bool bRanged, ETCEquipSlot Slot = ETCEquipSlot::MainHand)
	{
		FTCItemDef Def;
		Def.ItemId = Id;
		Def.DisplayName = Name;
		Def.IconBadge = Badge;
		Def.Description = Desc;
		Def.Category = ETCItemCategory::Weapon;
		Def.EquipSlot = Slot;
		Def.WeightLb = Weight;
		Def.ValueGP = Value;
		Def.WeaponDice.Count = Count;
		Def.WeaponDice.Sides = Sides;
		Def.WeaponDice.DamageTypeTag = DmgTag;
		Def.RangeCells = Range;
		Def.bFinesse = bFinesse;
		Def.bRanged = bRanged;
		return Def;
	}

	FTCItemDef MakeArmor(FName Id, const TCHAR* Name, const TCHAR* Badge, const TCHAR* Desc,
		float Weight, int32 Value, ETCEquipSlot Slot, int32 BaseAC, int32 MaxDex, int32 BonusAC)
	{
		FTCItemDef Def;
		Def.ItemId = Id;
		Def.DisplayName = Name;
		Def.IconBadge = Badge;
		Def.Description = Desc;
		Def.Category = ETCItemCategory::Armor;
		Def.EquipSlot = Slot;
		Def.WeightLb = Weight;
		Def.ValueGP = Value;
		Def.ArmorBaseAC = BaseAC;
		Def.MaxDexCap = MaxDex;
		Def.ACBonus = BonusAC;
		return Def;
	}


	/**
	 * 角色卡资产 → 运行时种子。
	 * CSV（Content/Data/DT_Characters.csv）经 import_character_roster.py 生成
	 * `<Project>/Content/Data/DA_CharacterRoster`；资产不存在时保留代码内置表，
	 * 这样新检出（生成资产不入库）与无头回归都不依赖资产是否存在。
	 */

	// ---- CSV 数据通道（策划改表即可，不需要打开编辑器）----
	// 表头见 Content/Data/DT_Characters.csv / DT_Classes.csv；资产 DA_*Roster 若存在，优先级高于 CSV。
	TArray<FString> SplitCsvLine(const FString& Line)
	{
		TArray<FString> Cells;
		// 必须保留空列：备注/标签列留空时如果剔除，后面所有列会整体左移一格
		// （实测后果：装备与动作集读成上一列的内容，角色光着手上场）
		Line.ParseIntoArray(Cells, TEXT(","), false);
		for (FString& Cell : Cells)
		{
			Cell.TrimStartAndEndInline();
		}
		return Cells;
	}

	FString CellOf(const TArray<FString>& Cells, int32 Index)
	{
		return Cells.IsValidIndex(Index) ? Cells[Index] : FString();
	}

	TArray<FName> SplitNames(const FString& Raw, const TCHAR* Sep)
	{
		TArray<FName> Out;
		TArray<FString> Parts;
		Raw.ParseIntoArray(Parts, Sep, true);
		for (const FString& Part : Parts)
		{
			FString Trimmed = Part;
			Trimmed.TrimStartAndEndInline();
			if (!Trimmed.IsEmpty())
			{
				Out.Add(FName(*Trimmed));
			}
		}
		return Out;
	}

	void ParseEquipment(const FString& Raw, TArray<FTCSlotItemEntry>& Out)
	{
		TArray<FString> Pairs;
		Raw.ParseIntoArray(Pairs, TEXT(";"), true);
		for (const FString& Pair : Pairs)
		{
			FString SlotName;
			FString ItemId;
			if (!Pair.Split(TEXT("="), &SlotName, &ItemId))
			{
				continue;
			}
			SlotName.TrimStartAndEndInline();
			ItemId.TrimStartAndEndInline();
			FTCSlotItemEntry Entry;
			Entry.Slot = UTCItemCatalog::ParseEquipSlotName(SlotName);
			Entry.ItemId = FName(*ItemId);
			if (Entry.Slot != ETCEquipSlot::None && !Entry.ItemId.IsNone())
			{
				Out.Add(Entry);
			}
		}
	}

	void ParseStacks(const FString& Raw, TArray<FTCItemStackEntry>& Out)
	{
		TArray<FString> Pairs;
		Raw.ParseIntoArray(Pairs, TEXT(";"), true);
		for (const FString& Pair : Pairs)
		{
			FString ItemId;
			FString CountText;
			if (!Pair.Split(TEXT(":"), &ItemId, &CountText))
			{
				continue;
			}
			ItemId.TrimStartAndEndInline();
			FTCItemStackEntry Entry;
			Entry.ItemId = FName(*ItemId);
			Entry.Count = FMath::Max(1, FCString::Atoi(*CountText));
			if (!Entry.ItemId.IsNone())
			{
				Out.Add(Entry);
			}
		}
	}

	bool ReadCsvRows(const TCHAR* RelativePath, TArray<TArray<FString>>& OutRows)
	{
		const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), RelativePath);
		FString Raw;
		if (!FFileHelper::LoadFileToString(Raw, *FullPath))
		{
			return false;
		}
		TArray<FString> Lines;
		Raw.ParseIntoArrayLines(Lines, false);
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			const FString& Line = Lines[Index];
			if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
			{
				continue;
			}
			// 首行表头跳过
			if (Index == 0 && Line.StartsWith(TEXT("CharacterId")))
			{
				continue;
			}
			if (Index == 0 && Line.StartsWith(TEXT("ClassId")))
			{
				continue;
			}
			OutRows.Add(SplitCsvLine(Line));
		}
		return OutRows.Num() > 0;
	}

	/** 车卡覆盖（最后写赢：内置 < CSV < 资产 < 玩家车卡） */
	FTCCharacterSeed GPlayerCard;
	FTCCharacterCard GPlayerCardSource;
	bool GHasPlayerCard = false;

	FTCCharacterSeed CardToSeed(const FTCCharacterCard& Card)
	{
		FTCCharacterSeed Seed;
		Seed.Id = Card.CharacterId;
		Seed.DisplayName = Card.DisplayName;
		Seed.ClassName = Card.ClassName.IsEmpty() ? Card.ClassId.ToString() : Card.ClassName;
		Seed.BackgroundName = Card.BackgroundName.IsEmpty() ? Card.BackgroundId.ToString() : Card.BackgroundName;
		Seed.Summary = Card.Summary;
		Seed.BadgeChar = Card.BadgeChar;
		Seed.FactionTagName = Card.FactionTagName;
		Seed.bUsesPartyInventory = Card.bUsesPartyInventory;
		Seed.AbilityScores = Card.AbilityScores;
		Seed.bHasAbilityScores = Card.bOverrideAbilityScores;
		Seed.ArmorClassOverride = Card.ArmorClassOverride;
		Seed.SkillTags = Card.SkillTags;
		Seed.LooseTags = Card.LooseTags;
		Seed.AbilityIds = Card.AbilityIds;
		Seed.DialogueScriptPath = Card.DialogueScriptPath;

		for (const FTCSlotItemEntry& Entry : Card.Equipment)
		{
			if (Entry.Slot != ETCEquipSlot::None && !Entry.ItemId.IsNone())
			{
				Seed.Equipment.Add(Entry.Slot, Entry.ItemId);
			}
		}
		for (const FTCItemStackEntry& Entry : Card.StartingItems)
		{
			if (!Entry.ItemId.IsNone() && Entry.Count > 0)
			{
				Seed.StartingItems.Add(TPair<FName, int32>(Entry.ItemId, Entry.Count));
			}
		}
		return Seed;
	}

	void MergeRosterAsset(TArray<FTCCharacterSeed>& InOutSeeds)
	{
		const UTCCharacterRosterDataAsset* Roster = LoadObject<UTCCharacterRosterDataAsset>(
			nullptr, TEXT("/Game/Data/DA_CharacterRoster.DA_CharacterRoster"));
		if (!Roster)
		{
			return;
		}

		for (const FTCCharacterCard& Card : Roster->Characters)
		{
			if (Card.CharacterId.IsNone())
			{
				continue;
			}

			FTCCharacterSeed Seed = CardToSeed(Card);

			// 同 Id 覆盖内置，新 Id 追加（策划可以只写要改的角色）
			const int32 Existing = InOutSeeds.IndexOfByPredicate(
				[&Card](const FTCCharacterSeed& Other) { return Other.Id == Card.CharacterId; });
			if (Existing != INDEX_NONE)
			{
				InOutSeeds[Existing] = MoveTemp(Seed);
			}
			else
			{
				InOutSeeds.Add(MoveTemp(Seed));
			}
		}

		UE_LOG(LogTemp, Log, TEXT("[Catalog] 角色卡资产覆盖 %d 条（DA_CharacterRoster）"), Roster->Characters.Num());
	}

	/** CSV → 种子（资产缺失或字段未覆盖时使用；同 Id 覆盖内置） */
	void MergeRosterCsv(TArray<FTCCharacterSeed>& InOutSeeds)
	{
		TArray<TArray<FString>> Rows;
		if (!ReadCsvRows(TEXT("Data/DT_Characters.csv"), Rows))
		{
			return;
		}

		for (const TArray<FString>& Cells : Rows)
		{
			FTCCharacterSeed Seed;
			Seed.Id = FName(*CellOf(Cells, 0));
			if (Seed.Id.IsNone())
			{
				continue;
			}
			Seed.DisplayName = CellOf(Cells, 1);
			Seed.ClassName = CellOf(Cells, 3);
			Seed.BackgroundName = CellOf(Cells, 5);
			Seed.Summary = CellOf(Cells, 6);
			Seed.BadgeChar = CellOf(Cells, 7);
			Seed.FactionTagName = CellOf(Cells, 8);
			Seed.bUsesPartyInventory = CellOf(Cells, 9) == TEXT("1");
			Seed.bHasAbilityScores = CellOf(Cells, 10) == TEXT("1");
			Seed.AbilityScores.Strength = FCString::Atoi(*CellOf(Cells, 11));
			Seed.AbilityScores.Dexterity = FCString::Atoi(*CellOf(Cells, 12));
			Seed.AbilityScores.Constitution = FCString::Atoi(*CellOf(Cells, 13));
			Seed.AbilityScores.Intelligence = FCString::Atoi(*CellOf(Cells, 14));
			Seed.AbilityScores.Wisdom = FCString::Atoi(*CellOf(Cells, 15));
			Seed.AbilityScores.Charisma = FCString::Atoi(*CellOf(Cells, 16));
			Seed.ArmorClassOverride = FCString::Atof(*CellOf(Cells, 17));
			Seed.AbilityIds = SplitNames(CellOf(Cells, 20), TEXT("|"));
			Seed.SkillTags = SplitNames(CellOf(Cells, 21), TEXT("|"));
			Seed.LooseTags = SplitNames(CellOf(Cells, 22), TEXT("|"));
			Seed.DialogueScriptPath = CellOf(Cells, 23);
			if (!Seed.bHasAbilityScores)
			{
				Seed.AbilityScores = FTCAbilityScores();
			}

			TArray<FTCSlotItemEntry> Equip;
			ParseEquipment(CellOf(Cells, 18), Equip);
			for (const FTCSlotItemEntry& Entry : Equip)
			{
				Seed.Equipment.Add(Entry.Slot, Entry.ItemId);
			}

			TArray<FTCItemStackEntry> Stacks;
			ParseStacks(CellOf(Cells, 19), Stacks);
			for (const FTCItemStackEntry& Entry : Stacks)
			{
				Seed.StartingItems.Add(TPair<FName, int32>(Entry.ItemId, Entry.Count));
			}

			const int32 Existing = InOutSeeds.IndexOfByPredicate(
				[&Seed](const FTCCharacterSeed& Other) { return Other.Id == Seed.Id; });
			if (Existing != INDEX_NONE)
			{
				InOutSeeds[Existing] = MoveTemp(Seed);
			}
			else
			{
				InOutSeeds.Add(MoveTemp(Seed));
			}
		}

		UE_LOG(LogTemp, Log, TEXT("[Catalog] 角色卡 CSV 覆盖 %d 条（DT_Characters.csv）"), Rows.Num());
	}

	/** 职业表 CSV（车卡用）；同 ClassId 覆盖内置 */
	void MergeClassCsv(TArray<FTCClassCard>& InOutClasses)
	{
		TArray<TArray<FString>> Rows;
		if (!ReadCsvRows(TEXT("Data/DT_Classes.csv"), Rows))
		{
			return;
		}

		for (const TArray<FString>& Cells : Rows)
		{
			FTCClassCard Card;
			Card.ClassId = FName(*CellOf(Cells, 0));
			if (Card.ClassId.IsNone())
			{
				continue;
			}
			Card.DisplayName = CellOf(Cells, 1);
			Card.Summary = CellOf(Cells, 2);
			Card.BadgeChar = CellOf(Cells, 3);
			Card.HitDieSides = FMath::Max(4, FCString::Atoi(*CellOf(Cells, 4)));
			Card.AbilityScores.Strength = FCString::Atoi(*CellOf(Cells, 5));
			Card.AbilityScores.Dexterity = FCString::Atoi(*CellOf(Cells, 6));
			Card.AbilityScores.Constitution = FCString::Atoi(*CellOf(Cells, 7));
			Card.AbilityScores.Intelligence = FCString::Atoi(*CellOf(Cells, 8));
			Card.AbilityScores.Wisdom = FCString::Atoi(*CellOf(Cells, 9));
			Card.AbilityScores.Charisma = FCString::Atoi(*CellOf(Cells, 10));
			ParseEquipment(CellOf(Cells, 11), Card.Equipment);
			ParseStacks(CellOf(Cells, 12), Card.StartingItems);
			Card.AbilityIds = SplitNames(CellOf(Cells, 13), TEXT("|"));
			Card.SkillTags = SplitNames(CellOf(Cells, 14), TEXT("|"));

			const int32 Existing = InOutClasses.IndexOfByPredicate(
				[&Card](const FTCClassCard& Other) { return Other.ClassId == Card.ClassId; });
			if (Existing != INDEX_NONE)
			{
				InOutClasses[Existing] = Card;
			}
			else
			{
				InOutClasses.Add(Card);
			}
		}

		UE_LOG(LogTemp, Log, TEXT("[Catalog] 职业卡 CSV 覆盖 %d 条（DT_Classes.csv）"), Rows.Num());
	}

	FTCItemDef MakeSimple(FName Id, const TCHAR* Name, const TCHAR* Badge, const TCHAR* Desc,
		ETCItemCategory Cat, float Weight, int32 Value, bool bConsumable = false, int32 HealCount = 0, int32 HealSides = 0, int32 HealFlat = 0, FName UseAbility = NAME_None)
	{
		FTCItemDef Def;
		Def.ItemId = Id;
		Def.DisplayName = Name;
		Def.IconBadge = Badge;
		Def.Description = Desc;
		Def.Category = Cat;
		Def.EquipSlot = ETCEquipSlot::None;
		Def.WeightLb = Weight;
		Def.ValueGP = Value;
		Def.bConsumable = bConsumable;
		Def.HealDice.Count = HealCount;
		Def.HealDice.Sides = HealSides;
		Def.HealDice.FlatBonus = HealFlat;
		Def.UseAbilityId = UseAbility;
		return Def;
	}
}

const TArray<FTCItemDef>& UTCItemCatalog::GetAllItems()
{
	static TArray<FTCItemDef> Items;
	if (Items.Num() == 0)
	{
		Items.Add(MakeWeapon(FName(TEXT("Weapon_Longsword")), TEXT("精钢长剑"), TEXT("剑"),
			TEXT("标准军用长剑，单手 1d8 挥砍伤害，可配合「破甲击」震慑或击倒敌人。"),
			3.0f, 15, 1, 8, TCTags::Damage::Slashing, 1, false, false));

		Items.Add(MakeWeapon(FName(TEXT("Weapon_LightCrossbow")), TEXT("轻型手弩"), TEXT("弩"),
			TEXT("精准远程弩具，8 格射程，1d8 穿刺伤害（受敏捷修正），高地攻击额外 +2 命中。"),
			5.0f, 25, 1, 8, TCTags::Damage::Piercing, 8, false, true));

		Items.Add(MakeWeapon(FName(TEXT("Weapon_Mace")), TEXT("神圣钉头锤"), TEXT("锤"),
			TEXT("牧师常用钝击兵器，1d6 钝击伤害，沉稳可靠。"),
			4.0f, 5, 1, 6, TCTags::Damage::Bludgeoning, 1, false, false));

		Items.Add(MakeWeapon(FName(TEXT("Weapon_Dagger")), TEXT("码头短匕"), TEXT("匕"),
			TEXT("轻便灵巧短刃，1d4 穿刺伤害，可使用力量或敏捷中较高者作为命中与伤害修正。"),
			1.0f, 2, 1, 4, TCTags::Damage::Piercing, 1, true, false));

		Items.Add(MakeArmor(FName(TEXT("Armor_Leather")), TEXT("镶钉皮甲"), TEXT("皮"),
			TEXT("轻甲：基础 AC 12 + 完整敏捷调整值，不影响潜行检定。"),
			13.0f, 45, ETCEquipSlot::Armor, 12, -1, 0));

		Items.Add(MakeArmor(FName(TEXT("Armor_ScaleMail")), TEXT("鳞甲"), TEXT("甲"),
			TEXT("中甲：基础 AC 13 + 敏捷调整值（上限 +2），兼顾防护与机动。"),
			30.0f, 50, ETCEquipSlot::Armor, 13, 2, 0));

		Items.Add(MakeArmor(FName(TEXT("Shield_Buckler")), TEXT("铁箍圆盾"), TEXT("盾"),
			TEXT("副手盾牌：装备后额外提供 +2 AC 防护。"),
			6.0f, 10, ETCEquipSlot::OffHand, 0, -1, 2));

		Items.Add(MakeArmor(FName(TEXT("Acc_RingOfProtection")), TEXT("护佑指环"), TEXT("戒"),
			TEXT("附魔银戒：佩戴后提供 +1 AC，并强化意志防护。"),
			0.1f, 100, ETCEquipSlot::Accessory, 0, -1, 1));

		Items.Add(MakeSimple(FName(TEXT("Potion_Healing")), TEXT("治疗药水"), TEXT("药"),
			TEXT("炼金红药：战斗中消耗「附赠动作」或探索时随时饮用，恢复 2d4 + 2 点生命值。"),
			ETCItemCategory::Consumable, 0.5f, 50, true, 2, 4, 2, FName(TEXT("UsePotion"))));

		Items.Add(MakeSimple(FName(TEXT("Bomb_AlchemistFire")), TEXT("炼金烈火瓶"), TEXT("火"),
			TEXT("投掷炸弹：射程 6 格、半径 1 格 AoE，造成 1d6 火焰伤害并点燃目标。"),
			ETCItemCategory::Consumable, 1.0f, 50, true, 0, 0, 0, FName(TEXT("FireBomb"))));

		// 毒瓶：把 State.Condition.Poisoned 从"只有状态定义"变成玩家可主动制造的减益。
		// 与烈火瓶同一条投掷管线（AoE 取格 + 落点表现），差别在"豁免失败才中毒"，所以对高体质目标收益递减。
		Items.Add(MakeSimple(FName(TEXT("Bomb_PoisonVial")), TEXT("蛇涎毒瓶"), TEXT("毒"),
			TEXT("投掷毒瓶：射程 6 格、半径 1 格 AoE。范围内单位进行 DC 13 体质豁免，失败受 1d4 毒素伤害并中毒 2 轮（攻击与检定劣势）。"),
			ETCItemCategory::Consumable, 0.5f, 40, true, 0, 0, 0, FName(TEXT("PoisonBomb"))));

		Items.Add(MakeSimple(FName(TEXT("Tool_ThievesTools")), TEXT("盗贼工具"), TEXT("具"),
			TEXT("精密开锁拨片与弹簧钳，尝试撬开上锁门禁与箱柜时使用。"),
			ETCItemCategory::Tool, 1.0f, 25));

		Items.Add(MakeSimple(FName(TEXT("Key_DockGate")), TEXT("码头铁门钥匙"), TEXT("钥"),
			TEXT("沉重的黄铜钥匙，刻有港务税关徽记，可开启东北方的「码头铁门」。"),
			ETCItemCategory::Quest, 0.1f, 0));

		Items.Add(MakeSimple(FName(TEXT("Clue_DockLedger")), TEXT("夜班账房凭证"), TEXT("证"),
			TEXT("盖有夜间核销印章的货单，可作为与码头守卫交涉的关键物证（解锁白色游说检定）。"),
			ETCItemCategory::Quest, 0.1f, 0));

		Items.Add(MakeSimple(FName(TEXT("Item_Gold")), TEXT("金币 (GP)"), TEXT("金"),
			TEXT("赤巴城通用标准金弗洛林货币。"),
			ETCItemCategory::Currency, 0.02f, 1));
	}
	return Items;
}

const FTCItemDef* UTCItemCatalog::FindItem(FName ItemId)
{
	if (ItemId.IsNone())
	{
		return nullptr;
	}

	for (const FTCItemDef& Def : GetAllItems())
	{
		if (Def.ItemId == ItemId)
		{
			return &Def;
		}
	}
	return nullptr;
}

FString UTCItemCatalog::GetItemDisplayName(FName ItemId)
{
	if (const FTCItemDef* Def = FindItem(ItemId))
	{
		return Def->DisplayName;
	}
	return ItemId.ToString();
}

const TArray<FTCCharacterSeed>& UTCItemCatalog::GetAllCharacterSeeds()
{
	static const TArray<FTCCharacterSeed> Seeds = []()
	{
		TArray<FTCCharacterSeed> Out;

		auto AddSeed = [&Out](FName Id, const TCHAR* Name, const TCHAR* Class, const TCHAR* Background,
			const TCHAR* Summary, const TCHAR* Badge, TArray<TPair<ETCEquipSlot, FName>> Equip)
		{
			FTCCharacterSeed Seed;
			Seed.Id = Id;
			Seed.DisplayName = Name;
			Seed.ClassName = Class;
			Seed.BackgroundName = Background;
			Seed.Summary = Summary;
			Seed.BadgeChar = Badge;
			for (const TPair<ETCEquipSlot, FName>& Pair : Equip)
			{
				Seed.Equipment.Add(Pair.Key, Pair.Value);
			}
			Out.Add(MoveTemp(Seed));
			return Out.Num() - 1;
		};

		const int32 Investigator = AddSeed(FName(TEXT("Party_Investigator")),
			TEXT("调查员"), TEXT("战士 · 战地侦探"), TEXT("退伍士兵"),
			TEXT("擅长近战剑术、现场勘查与社会交涉的多面手，兼具强悍正面对抗与远程轻弩压制。"),
			TEXT("查"),
			{
				{ ETCEquipSlot::MainHand, FName(TEXT("Weapon_Longsword")) },
				{ ETCEquipSlot::Armor, FName(TEXT("Armor_Leather")) }
			});
		Out[Investigator].bUsesPartyInventory = true;
		Out[Investigator].bHasAbilityScores = true;
		Out[Investigator].AbilityScores.Strength = 16;
		Out[Investigator].AbilityScores.Dexterity = 14;
		Out[Investigator].AbilityScores.Constitution = 14;
		Out[Investigator].AbilityScores.Intelligence = 14;
		Out[Investigator].AbilityScores.Wisdom = 14;
		Out[Investigator].AbilityScores.Charisma = 14;
		Out[Investigator].ArmorClassOverride = 14.f;
		Out[Investigator].SkillTags = {
			FName(TEXT("Skill.Insight")), FName(TEXT("Skill.Investigation")),
			FName(TEXT("Skill.Persuasion")), FName(TEXT("Skill.SleightOfHand")),
			FName(TEXT("Skill.Athletics"))
		};
		Out[Investigator].AbilityIds = {
			FName(TEXT("Attack")), FName(TEXT("RangedAttack")), FName(TEXT("PowerStrike")),
			FName(TEXT("Shove")), FName(TEXT("FireBomb")), FName(TEXT("PoisonBomb")),
			FName(TEXT("UsePotion")), FName(TEXT("Dash")), FName(TEXT("Disengage")), FName(TEXT("Dodge"))
		};
		Out[Investigator].StartingItems = {
			{ FName(TEXT("Weapon_LightCrossbow")), 1 },
			{ FName(TEXT("Potion_Healing")), 2 },
			{ FName(TEXT("Bomb_AlchemistFire")), 1 },
			{ FName(TEXT("Bomb_PoisonVial")), 1 },
			{ FName(TEXT("Tool_ThievesTools")), 1 },
			{ FName(TEXT("Item_Gold")), 25 }
		};

		const int32 Cleric = AddSeed(FName(TEXT("Party_Cleric")),
			TEXT("牧师"), TEXT("牧师 · 光明域"), TEXT("神殿侍僧"),
			TEXT("队伍的辅助与恢复核心，掌握神导术、祝福术、治愈真言与光耀圣火。"),
			TEXT("牧"),
			{
				{ ETCEquipSlot::MainHand, FName(TEXT("Weapon_Mace")) },
				{ ETCEquipSlot::Armor, FName(TEXT("Armor_ScaleMail")) },
				{ ETCEquipSlot::OffHand, FName(TEXT("Shield_Buckler")) }
			});
		Out[Cleric].bHasAbilityScores = true;
		Out[Cleric].AbilityScores.Strength = 12;
		Out[Cleric].AbilityScores.Dexterity = 12;
		Out[Cleric].AbilityScores.Constitution = 14;
		Out[Cleric].AbilityScores.Intelligence = 12;
		Out[Cleric].AbilityScores.Wisdom = 16;
		Out[Cleric].AbilityScores.Charisma = 12;
		Out[Cleric].ArmorClassOverride = 15.f;
		Out[Cleric].SkillTags = {
			FName(TEXT("Skill.Insight")), FName(TEXT("Skill.Religion")), FName(TEXT("Skill.Medicine"))
		};
		Out[Cleric].AbilityIds = {
			FName(TEXT("Attack")), FName(TEXT("SacredFlame")), FName(TEXT("HealingWord")),
			FName(TEXT("CureWounds")), FName(TEXT("Bless")), FName(TEXT("UsePotion")),
			FName(TEXT("Dodge")), FName(TEXT("Disengage")), FName(TEXT("Dash"))
		};

		// 敌人与玩家走同一张表：同样有职业、背景、装备栏（AC/武器骰都从装备算，不再特化）
		const int32 Guard01 = AddSeed(FName(TEXT("NPC_DockGuard_01")),
			TEXT("码头守卫队长"), TEXT("税关卫兵 · 队长"), TEXT("港务哨兵"),
			TEXT("把守码头正门的资深守卫，随身携带铁门钥匙。"),
			TEXT("卫"),
			{
				{ ETCEquipSlot::MainHand, FName(TEXT("Weapon_Longsword")) },
				{ ETCEquipSlot::Armor, FName(TEXT("Armor_ScaleMail")) }
			});
		Out[Guard01].bHasAbilityScores = true;
		Out[Guard01].AbilityScores.Strength = 14;
		Out[Guard01].AbilityScores.Dexterity = 12;
		Out[Guard01].AbilityScores.Constitution = 12;
		Out[Guard01].ArmorClassOverride = 12.f;
		Out[Guard01].DialogueScriptPath = TEXT("/Game/Dialogue/D_VS_GateGuard.D_VS_GateGuard");
		Out[Guard01].AbilityIds = {
			FName(TEXT("Attack")), FName(TEXT("RangedAttack")), FName(TEXT("PowerStrike")),
			FName(TEXT("Shove")), FName(TEXT("FireBomb")), FName(TEXT("PoisonBomb")),
			FName(TEXT("UsePotion")), FName(TEXT("Dash")), FName(TEXT("Disengage")), FName(TEXT("Dodge"))
		};

		const int32 Guard02 = AddSeed(FName(TEXT("NPC_DockGuard_02")),
			TEXT("高台弩手"), TEXT("税关射手"), TEXT("哨塔弓弩手"),
			TEXT("盘踞在东侧 2m 木质栈道上的远程弩手，占据高地射界优势。"),
			TEXT("弩"),
			{
				{ ETCEquipSlot::MainHand, FName(TEXT("Weapon_LightCrossbow")) },
				{ ETCEquipSlot::Armor, FName(TEXT("Armor_Leather")) }
			});
		Out[Guard02].bHasAbilityScores = true;
		Out[Guard02].AbilityScores.Strength = 10;
		Out[Guard02].AbilityScores.Dexterity = 16;
		Out[Guard02].AbilityScores.Constitution = 12;
		Out[Guard02].ArmorClassOverride = 13.f;
		Out[Guard02].LooseTags = { FName(TEXT("Combat.Range.Ranged")) };
		Out[Guard02].AbilityIds = {
			FName(TEXT("Attack")), FName(TEXT("RangedAttack")), FName(TEXT("PowerStrike")),
			FName(TEXT("Shove")), FName(TEXT("FireBomb")), FName(TEXT("PoisonBomb")),
			FName(TEXT("UsePotion")), FName(TEXT("Dash")), FName(TEXT("Disengage")), FName(TEXT("Dodge"))
		};

		// 优先级：内置表 < DT_Characters.csv < DA_CharacterRoster（资产最灵活，CSV 最方便改）
		MergeRosterCsv(Out);
		MergeRosterAsset(Out);

		return Out;
	}();
	return Seeds;
}

const TArray<FTCClassCard>& UTCItemCatalog::GetAllClasses()
{
	static const TArray<FTCClassCard> Classes = []()
	{
		TArray<FTCClassCard> Out;

		auto MakeClass = [&Out](FName Id, const TCHAR* Name, const TCHAR* Summary, const TCHAR* Badge,
			int32 HitDie, int32 Str, int32 Dex, int32 Con, int32 Int, int32 Wis, int32 Cha,
			TArray<FName> Abilities, TArray<FName> Skills,
			TArray<FTCSlotItemEntry> Equip, TArray<FTCItemStackEntry> Items)
		{
			FTCClassCard Card;
			Card.ClassId = Id;
			Card.DisplayName = Name;
			Card.Summary = Summary;
			Card.BadgeChar = Badge;
			Card.HitDieSides = HitDie;
			Card.AbilityScores.Strength = Str;
			Card.AbilityScores.Dexterity = Dex;
			Card.AbilityScores.Constitution = Con;
			Card.AbilityScores.Intelligence = Int;
			Card.AbilityScores.Wisdom = Wis;
			Card.AbilityScores.Charisma = Cha;
			Card.AbilityIds = MoveTemp(Abilities);
			Card.SkillTags = MoveTemp(Skills);
			Card.Equipment = MoveTemp(Equip);
			Card.StartingItems = MoveTemp(Items);
			Out.Add(MoveTemp(Card));
		};

		// 战士（沿用现有调查员的数值，保证迁移前后一致）
		MakeClass(FName(TEXT("Fighter")), TEXT("战士"), TEXT("近战压制与远程轻弩兼备的正面战力，强韧且稳定。"), TEXT("战"), 10,
			16, 14, 14, 14, 14, 14,
			{ FName(TEXT("Attack")), FName(TEXT("RangedAttack")), FName(TEXT("PowerStrike")),
			  FName(TEXT("Shove")), FName(TEXT("FireBomb")), FName(TEXT("PoisonBomb")),
			  FName(TEXT("UsePotion")), FName(TEXT("Dash")), FName(TEXT("Disengage")), FName(TEXT("Dodge")) },
			{ FName(TEXT("Skill.Insight")), FName(TEXT("Skill.Investigation")), FName(TEXT("Skill.Persuasion")),
			  FName(TEXT("Skill.SleightOfHand")), FName(TEXT("Skill.Athletics")) },
			{ { ETCEquipSlot::MainHand, FName(TEXT("Weapon_Longsword")) },
			  { ETCEquipSlot::Armor, FName(TEXT("Armor_Leather")) } },
			{ { FName(TEXT("Weapon_LightCrossbow")), 1 }, { FName(TEXT("Potion_Healing")), 2 },
			  { FName(TEXT("Bomb_AlchemistFire")), 1 }, { FName(TEXT("Bomb_PoisonVial")), 1 },
			  { FName(TEXT("Tool_ThievesTools")), 1 }, { FName(TEXT("Item_Gold")), 25 } });

		// 游荡者：灵巧短匕 + 潜行/撬锁，靠机动与毒瓶而不是硬顶
		MakeClass(FName(TEXT("Rogue")), TEXT("游荡者"), TEXT("灵巧短刃与潜行撬锁的行家，绕后偷袭与毒瓶消耗是主要手段。"), TEXT("游"), 8,
			12, 17, 12, 14, 10, 12,
			{ FName(TEXT("Attack")), FName(TEXT("RangedAttack")), FName(TEXT("Shove")),
			  FName(TEXT("FireBomb")), FName(TEXT("PoisonBomb")), FName(TEXT("UsePotion")),
			  FName(TEXT("Dash")), FName(TEXT("Disengage")), FName(TEXT("Dodge")) },
			{ FName(TEXT("Skill.Stealth")), FName(TEXT("Skill.SleightOfHand")), FName(TEXT("Skill.Acrobatics")),
			  FName(TEXT("Skill.Investigation")), FName(TEXT("Skill.Perception")) },
			{ { ETCEquipSlot::MainHand, FName(TEXT("Weapon_Dagger")) },
			  { ETCEquipSlot::Armor, FName(TEXT("Armor_Leather")) } },
			{ { FName(TEXT("Weapon_LightCrossbow")), 1 }, { FName(TEXT("Potion_Healing")), 1 },
			  { FName(TEXT("Bomb_PoisonVial")), 2 }, { FName(TEXT("Tool_ThievesTools")), 1 },
			  { FName(TEXT("Item_Gold")), 15 } });

		// 牧师：圣火/治疗/祝福，法术前排唯一能奶的角色
		MakeClass(FName(TEXT("Cleric")), TEXT("牧师"), TEXT("队伍的恢复与增益核心，圣火术提供稳定远程输出。"), TEXT("牧"), 8,
			12, 12, 14, 12, 16, 12,
			{ FName(TEXT("Attack")), FName(TEXT("SacredFlame")), FName(TEXT("HealingWord")),
			  FName(TEXT("CureWounds")), FName(TEXT("Bless")), FName(TEXT("UsePotion")),
			  FName(TEXT("Dodge")), FName(TEXT("Disengage")), FName(TEXT("Dash")) },
			{ FName(TEXT("Skill.Insight")), FName(TEXT("Skill.Religion")), FName(TEXT("Skill.Medicine")) },
			{ { ETCEquipSlot::MainHand, FName(TEXT("Weapon_Mace")) },
			  { ETCEquipSlot::Armor, FName(TEXT("Armor_ScaleMail")) },
			  { ETCEquipSlot::OffHand, FName(TEXT("Shield_Buckler")) } },
			{ { FName(TEXT("Potion_Healing")), 2 }, { FName(TEXT("Item_Gold")), 10 } });

		MergeClassCsv(Out);

		if (const UTCClassRosterDataAsset* Roster = LoadObject<UTCClassRosterDataAsset>(
			nullptr, TEXT("/Game/Data/DA_ClassRoster.DA_ClassRoster")))
		{
			for (const FTCClassCard& Card : Roster->Classes)
			{
				if (Card.ClassId.IsNone())
				{
					continue;
				}
				const int32 Existing = Out.IndexOfByPredicate(
					[&Card](const FTCClassCard& Other) { return Other.ClassId == Card.ClassId; });
				if (Existing != INDEX_NONE)
				{
					Out[Existing] = Card;
				}
				else
				{
					Out.Add(Card);
				}
			}
			UE_LOG(LogTemp, Log, TEXT("[Catalog] 职业卡资产覆盖 %d 条（DA_ClassRoster）"), Roster->Classes.Num());
		}

		return Out;
	}();

	return Classes;
}

FTCCharacterCard UTCItemCatalog::MakePlayerCardFromClass(const FTCClassCard& Class, const FString& DisplayName)
{
	FTCCharacterCard Card;
	Card.CharacterId = FName(TEXT("Party_Investigator"));
	Card.DisplayName = DisplayName.IsEmpty() ? FString(TEXT("调查员")) : DisplayName;
	Card.ClassId = Class.ClassId;
	Card.ClassName = Class.DisplayName;
	Card.BackgroundId = FName(TEXT("Background_Soldier"));
	Card.BackgroundName = TEXT("退伍士兵");
	Card.Summary = Class.Summary;
	Card.BadgeChar = Class.BadgeChar.IsEmpty() ? TEXT("查") : Class.BadgeChar;
	Card.FactionTagName = TEXT("Party");
	Card.bUsesPartyInventory = true;
	Card.bOverrideAbilityScores = true;
	Card.AbilityScores = Class.AbilityScores;
	// 0 = 由装备算 AC：选牧师就该吃到盾牌加值，而不是把数字写死
	Card.ArmorClassOverride = 0.f;
	Card.AbilityIds = Class.AbilityIds;
	Card.SkillTags = Class.SkillTags;
	Card.Equipment = Class.Equipment;
	Card.StartingItems = Class.StartingItems;
	return Card;
}

void UTCItemCatalog::ApplyPlayerCharacterCard(const FTCCharacterCard& Card)
{
	if (Card.CharacterId.IsNone())
	{
		return;
	}

	GPlayerCard = CardToSeed(Card);
	GPlayerCardSource = Card;
	GHasPlayerCard = true;
	UE_LOG(LogTemp, Log, TEXT("[Catalog] 应用车卡：%s -> %s（动作 %d 项）"),
		*Card.CharacterId.ToString(), *Card.ClassId.ToString(), GPlayerCard.AbilityIds.Num());
}

void UTCItemCatalog::ResetPlayerCharacterCard()
{
	GHasPlayerCard = false;
	GPlayerCard = FTCCharacterSeed();
	GPlayerCardSource = FTCCharacterCard();
}

bool UTCItemCatalog::GetPlayerCharacterCard(FTCCharacterCard& OutCard)
{
	if (!GHasPlayerCard)
	{
		return false;
	}
	OutCard = GPlayerCardSource;
	return true;
}

bool UTCItemCatalog::HasPlayerCharacterCard()
{
	return GHasPlayerCard;
}

ETCEquipSlot UTCItemCatalog::ParseEquipSlotName(const FString& InName)
{
	const FString Name = InName.ToLower();
	if (Name == TEXT("mainhand") || Name == TEXT("main")) { return ETCEquipSlot::MainHand; }
	if (Name == TEXT("offhand") || Name == TEXT("off")) { return ETCEquipSlot::OffHand; }
	if (Name == TEXT("armor") || Name == TEXT("body")) { return ETCEquipSlot::Armor; }
	if (Name == TEXT("accessory") || Name == TEXT("ring")) { return ETCEquipSlot::Accessory; }
	return ETCEquipSlot::None;
}

const FTCClassCard* UTCItemCatalog::FindClassCard(FName ClassId)
{
	for (const FTCClassCard& Card : GetAllClasses())
	{
		if (Card.ClassId == ClassId)
		{
			return &Card;
		}
	}
	return nullptr;
}

const FTCCharacterSeed* UTCItemCatalog::FindCharacterSeed(const FTCEntityId& EntityId)
{
	if (!EntityId.IsValid())
	{
		return nullptr;
	}

	// 车卡结果优先：玩家本局的选择凌驾于 CSV/资产/内置
	if (GHasPlayerCard && GPlayerCard.Id == EntityId.Id)
	{
		return &GPlayerCard;
	}

	for (const FTCCharacterSeed& Seed : GetAllCharacterSeeds())
	{
		if (Seed.Id == EntityId.Id)
		{
			return &Seed;
		}
	}
	return nullptr;
}

FString UTCItemCatalog::GetCharacterBadgeChar(const FTCEntityId& EntityId)
{
	if (const FTCCharacterSeed* Seed = FindCharacterSeed(EntityId))
	{
		return Seed->BadgeChar;
	}
	return TEXT("？");
}

FTCCharacterProfile UTCItemCatalog::GetCharacterProfile(const FTCEntityId& EntityId)
{
	FTCCharacterProfile Profile;

	if (const FTCCharacterSeed* Seed = FindCharacterSeed(EntityId))
	{
		Profile.DisplayName = Seed->DisplayName;
		Profile.ClassName = Seed->ClassName;
		Profile.Level = 1;
		Profile.BackgroundName = Seed->BackgroundName;
		Profile.Summary = Seed->Summary;
		return Profile;
	}

	Profile.DisplayName = EntityId.IsValid() ? EntityId.ToString() : TEXT("未知目标");
	Profile.ClassName = TEXT("冒险者");
	return Profile;
}

int32 UTCItemCatalog::ComputeArmorClassWithEquipment(
	const UObject* WorldContext,
	const FTCEntityId& EntityId,
	int32 DexMod,
	int32 BaseFallbackAC,
	ETCCoverLevel Cover,
	TArray<FTCModifierBreakdown>* OutBreakdown)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;

	// 未穿护甲时的天然 AC：调用方传 INDEX_NONE 表示按 5e 取 10 + 敏捷修正。
	// 不能拿"当前 AC 属性"兜底——那是上一次穿甲计算的结果，卸甲后 AC 会卡住甚至叠加。
	if (BaseFallbackAC < 0)
	{
		BaseFallbackAC = 10 + DexMod;
	}

	int32 AC = BaseFallbackAC;
	bool bHasEquippedArmor = false;

	if (Ledger)
	{
		const FName ArmorId = Ledger->GetEquippedItem(EntityId, ETCEquipSlot::Armor);
		if (const FTCItemDef* ArmorDef = FindItem(ArmorId))
		{
			bHasEquippedArmor = true;
			const int32 CappedDex = (ArmorDef->MaxDexCap >= 0) ? FMath::Min(DexMod, ArmorDef->MaxDexCap) : DexMod;
			AC = ArmorDef->ArmorBaseAC + CappedDex;
			if (OutBreakdown)
			{
				OutBreakdown->Add(FTCModifierBreakdown(FText::FromString(ArmorDef->DisplayName), ArmorDef->ArmorBaseAC));
				if (CappedDex != 0)
				{
					OutBreakdown->Add(FTCModifierBreakdown(NSLOCTEXT("TC", "ArmorDex", "敏捷修正"), CappedDex));
				}
			}
		}

		const FName OffHandId = Ledger->GetEquippedItem(EntityId, ETCEquipSlot::OffHand);
		if (const FTCItemDef* OffHandDef = FindItem(OffHandId))
		{
			if (OffHandDef->ACBonus != 0)
			{
				AC += OffHandDef->ACBonus;
				if (OutBreakdown)
				{
					OutBreakdown->Add(FTCModifierBreakdown(FText::FromString(OffHandDef->DisplayName), OffHandDef->ACBonus));
				}
			}
		}

		const FName AccId = Ledger->GetEquippedItem(EntityId, ETCEquipSlot::Accessory);
		if (const FTCItemDef* AccDef = FindItem(AccId))
		{
			if (AccDef->ACBonus != 0)
			{
				AC += AccDef->ACBonus;
				if (OutBreakdown)
				{
					OutBreakdown->Add(FTCModifierBreakdown(FText::FromString(AccDef->DisplayName), AccDef->ACBonus));
				}
			}
		}
	}

	if (!bHasEquippedArmor && OutBreakdown)
	{
		OutBreakdown->Add(FTCModifierBreakdown(NSLOCTEXT("TC", "BaseAC", "基础护甲"), BaseFallbackAC));
	}

	const int32 CoverBonus = UTCDnDRuleLibrary::GetCoverACBonus(Cover);
	AC += CoverBonus;
	if (OutBreakdown && CoverBonus > 0)
	{
		OutBreakdown->Add(FTCModifierBreakdown(
			Cover == ETCCoverLevel::ThreeQuarters
				? NSLOCTEXT("TC", "CoverThreeQuarter", "四分之三掩体")
				: NSLOCTEXT("TC", "CoverHalf", "半身掩体"),
			CoverBonus));
	}

	return AC;
}

void UTCItemCatalog::ResolveWeaponProfile(
	const UObject* WorldContext,
	const FTCEntityId& EntityId,
	bool bRequestRanged,
	FTCDiceExpr& OutDice,
	int32& OutRangeCells,
	bool& OutFinesse,
	bool& OutRanged,
	FString& OutWeaponName)
{
	// 默认武装
	OutDice.Count = 1;
	OutDice.Sides = 8;
	OutDice.FlatBonus = 0;
	OutDice.DamageTypeTag = TCTags::Damage::Slashing;
	OutRangeCells = 1;
	OutFinesse = false;
	OutRanged = false;
	OutWeaponName = TEXT("近战武器");

	if (bRequestRanged)
	{
		OutDice.Count = 1;
		OutDice.Sides = 8;
		OutDice.DamageTypeTag = TCTags::Damage::Piercing;
		OutRangeCells = 8;
		OutRanged = true;
		OutWeaponName = TEXT("轻型手弩");
		return;
	}

	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (Ledger)
	{
		const FName MainHandId = Ledger->GetEquippedItem(EntityId, ETCEquipSlot::MainHand);
		if (const FTCItemDef* Weapon = FindItem(MainHandId))
		{
			if (Weapon->Category == ETCItemCategory::Weapon)
			{
				OutDice = Weapon->WeaponDice;
				OutRangeCells = FMath::Max(1, Weapon->RangeCells);
				OutFinesse = Weapon->bFinesse;
				OutRanged = Weapon->bRanged;
				OutWeaponName = Weapon->DisplayName;
				return;
			}
		}
	}

	if (EntityId.Id == FName(TEXT("NPC_DockGuard_02")))
	{
		OutDice.Count = 1;
		OutDice.Sides = 8;
		OutDice.DamageTypeTag = TCTags::Damage::Piercing;
		OutRangeCells = 8;
		OutRanged = true;
		OutWeaponName = TEXT("军用弩");
	}
	else if (EntityId.Id == FName(TEXT("Party_Cleric")))
	{
		OutDice.Count = 1;
		OutDice.Sides = 6;
		OutDice.DamageTypeTag = TCTags::Damage::Bludgeoning;
		OutRangeCells = 1;
		OutWeaponName = TEXT("钉头锤");
	}
}
