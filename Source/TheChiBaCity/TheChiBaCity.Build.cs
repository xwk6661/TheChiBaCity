// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;

public class TheChiBaCity : ModuleRules
{
	public TheChiBaCity(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TCCore",
			"TCWorld",
			"TCRPG",
			"TCGrid",
			"TCCombat",
			"TCDialogue",
			"TCInteraction",
			"TCUI",
			"TCAutomation",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"EnhancedInput",
			"UMG",
			// UE 5.9：Cascade（旧粒子）已拆分为 FX/Cascade 插件，粒子资产/组件类型位于 CascadeRuntime
			"CascadeRuntime"
		});
	}
}
