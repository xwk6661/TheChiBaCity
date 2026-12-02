// Copyright TheChiBaCity. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class TheChiBaCityEditor : ModuleRules
{
	public TheChiBaCityEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UnrealEd",
			"TCCore",
			"TCWorld",
			"TCRPG",
			"TCGrid",
			"TCCombat",
			"TCInteraction",
			"TCUI",
			"TCDialogue",
			"GameplayTags",
			"NavigationSystem",
			"EditorSubsystem",
			"Slate",
			"SlateCore"
		});

		string ProjectRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", ".."));
		if (File.Exists(Path.Combine(ProjectRoot, "Plugins", "SUDS", "SUDS.uplugin")))
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "SUDS", "SUDSEditor" });
		}
	}
}
