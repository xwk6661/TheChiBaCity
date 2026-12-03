// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;

public class TCUI : ModuleRules
{
	public TCUI(ReadOnlyTargetRules Target) : base(Target)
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
			"TCCombat",
			"TCDialogue",
			"GameplayAbilities",
			"GameplayTags",
			"UMG",
			"Slate",
			"SlateCore",
			"InputCore"
		});
	}
}
