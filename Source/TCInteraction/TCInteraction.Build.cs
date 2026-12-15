// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;

public class TCInteraction : ModuleRules
{
	public TCInteraction(ReadOnlyTargetRules Target) : base(Target)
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
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"EnhancedInput",
			"InputCore",
			"NavigationSystem",
			"AIModule",
			"UMG",
			"Slate",
			"SlateCore",
			// UE 5.9：Cascade（旧粒子）已拆分为 FX/Cascade 插件，粒子资产/组件类型位于 CascadeRuntime
			"CascadeRuntime"
		});
	}
}
