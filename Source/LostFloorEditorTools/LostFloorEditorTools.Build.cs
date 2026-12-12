// LOST FLOOR - エディタ専用ツール（テストマップ・Layout アセットの生成, LF-DEV-010）

using UnrealBuildTool;

public class LostFloorEditorTools : ModuleRules
{
	public LostFloorEditorTools(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"UnrealEd",
			"AssetRegistry",
			"LostFloor"
		});
	}
}
