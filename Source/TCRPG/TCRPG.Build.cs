// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;

public class TCRPG : ModuleRules
{
	public TCRPG(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TCCore",
			"TCWorld",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"Json",
			"JsonUtilities"
		});
	}
}
