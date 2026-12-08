// LOST FLOOR - 自動テスト専用モジュール（Editor のみ, 技術設計書 §8）

using UnrealBuildTool;

public class LostFloorTests : ModuleRules
{
	public LostFloorTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"LostFloor"
		});
	}
}
