// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;

public class TCCombat : ModuleRules
{
	public TCCombat(ReadOnlyTargetRules Target) : base(Target)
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
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"AIModule",
			"NavigationSystem",
			// 战斗表现层：跳字用 WidgetComponent + Slate（引擎模块，不引入对 TCUI 的依赖）
			"UMG",
			"Slate",
			"SlateCore",
			// UE 5.9：Cascade（旧粒子）已拆分为 FX/Cascade 插件，粒子资产/组件类型位于 CascadeRuntime
			"CascadeRuntime"
		});
	}
}
