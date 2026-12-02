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
			"UMG"
		});
	}
}
