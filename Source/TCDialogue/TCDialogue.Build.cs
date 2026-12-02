// Copyright TheChiBaCity. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class TCDialogue : ModuleRules
{
	public TCDialogue(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TCCore",
			"TCWorld",
			"GameplayTags",
			"Json",
			"JsonUtilities",
			"SUDS"
		});

		// SUDS 版本锚点：Plugins/SUDS（外部源固定 commit，见 README §5.4）。
		// 缺失时由 M0 门禁拦截，不允许静默降级，避免对话层被悄悄阉割。
		string ProjectRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", ".."));
		bool bHasSUDS = File.Exists(Path.Combine(ProjectRoot, "Plugins", "SUDS", "SUDS.uplugin"));
		PublicDefinitions.Add(bHasSUDS ? "WITH_SUDS=1" : "WITH_SUDS=0");
	}
}
