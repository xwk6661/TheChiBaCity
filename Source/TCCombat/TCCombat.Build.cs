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
			"NavigationSystem"
		});
	}
}
