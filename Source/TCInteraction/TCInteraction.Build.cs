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
			"SlateCore"
		});
	}
}
