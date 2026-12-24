using UnrealBuildTool;
using System.Collections.Generic;

public class PrimalSilenceTarget : TargetRules
{
	public PrimalSilenceTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PrimalSilence");
	}
}
