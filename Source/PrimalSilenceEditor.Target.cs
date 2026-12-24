using UnrealBuildTool;
using System.Collections.Generic;

public class PrimalSilenceEditorTarget : TargetRules
{
	public PrimalSilenceEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PrimalSilence");
	}
}
