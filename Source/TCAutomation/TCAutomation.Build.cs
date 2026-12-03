// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;

public class TCAutomation : ModuleRules
{
	public TCAutomation(ReadOnlyTargetRules Target) : base(Target)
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
			"Json",
			"JsonUtilities",
			"RenderCore",
			"RHI",
			"NavigationSystem",
			"AIModule",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks"
		});
	}
}
