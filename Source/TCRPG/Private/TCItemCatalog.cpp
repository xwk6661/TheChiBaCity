// Copyright TheChiBaCity. All Rights Reserved.

#include "TCItemCatalog.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCDnDRuleLibrary.h"
#include "TCGameplayTags.h"
#include "Engine/World.h"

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
		Out[Investigator].StartingItems = {
			{ FName(TEXT("Weapon_LightCrossbow")), 1 },
			{ FName(TEXT("Potion_Healing")), 2 },
			{ FName(TEXT("Bomb_AlchemistFire")), 1 },
			{ FName(TEXT("Bomb_PoisonVial")), 1 },
			{ FName(TEXT("Tool_ThievesTools")), 1 },
			{ FName(TEXT("Item_Gold")), 25 }
		};

		AddSeed(FName(TEXT("Party_Cleric")),
			TEXT("牧师"), TEXT("牧师 · 光明域"), TEXT("神殿侍僧"),
			TEXT("队伍的辅助与恢复核心，掌握神导术、祝福术、治愈真言与光耀圣火。"),
			TEXT("牧"),
			{
				{ ETCEquipSlot::MainHand, FName(TEXT("Weapon_Mace")) },
				{ ETCEquipSlot::Armor, FName(TEXT("Armor_ScaleMail")) },
				{ ETCEquipSlot::OffHand, FName(TEXT("Shield_Buckler")) }
			});

		// 敌人与玩家走同一张表：同样有职业、背景、装备栏（AC/武器骰都从装备算，不再特化）
		AddSeed(FName(TEXT("NPC_DockGuard_01")),
			TEXT("码头守卫队长"), TEXT("税关卫兵 · 队长"), TEXT("港务哨兵"),
			TEXT("把守码头正门的资深守卫，随身携带铁门钥匙。"),
			TEXT("卫"),
			{
				{ ETCEquipSlot::MainHand, FName(TEXT("Weapon_Longsword")) },
				{ ETCEquipSlot::Armor, FName(TEXT("Armor_ScaleMail")) }
			});

		AddSeed(FName(TEXT("NPC_DockGuard_02")),
			TEXT("高台弩手"), TEXT("税关射手"), TEXT("哨塔弓弩手"),
			TEXT("盘踞在东侧 2m 木质栈道上的远程弩手，占据高地射界优势。"),
			TEXT("弩"),
			{
				{ ETCEquipSlot::MainHand, FName(TEXT("Weapon_LightCrossbow")) },
				{ ETCEquipSlot::Armor, FName(TEXT("Armor_Leather")) }
			});

		return Out;
	}();
	return Seeds;
}

const FTCCharacterSeed* UTCItemCatalog::FindCharacterSeed(const FTCEntityId& EntityId)
{
	if (!EntityId.IsValid())
	{
		return nullptr;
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
