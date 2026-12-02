// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;

public class TCGrid : ModuleRules
{
	public TCGrid(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TCCore",
			"GameplayTags",
			"NavigationSystem"
		});
	}
}
