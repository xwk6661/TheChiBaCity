// Copyright TheChiBaCity. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class TheChiBaCityTarget : TargetRules
{
	public TheChiBaCityTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_6;

		ExtraModuleNames.AddRange(new string[]
		{
			"TCCore",
			"TCWorld",
			"TCRPG",
			"TCGrid",
			"TCCombat",
			"TCDialogue",
			"TCInteraction",
			"TCUI",
			"TCAutomation",
			"TheChiBaCity"
		});
	}
}
