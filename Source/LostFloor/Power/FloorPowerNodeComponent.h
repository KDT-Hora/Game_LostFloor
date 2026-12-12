// LOST FLOOR - 電力ノードコンポーネント
// 参照仕様: LF-PWR-001〜007、技術設計書 §5.2 / §6、決定書 §2.1

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Power/FloorPowerTypes.h"
#include "FloorPowerNodeComponent.generated.h"

struct FFloorPowerNodeDesc;
class AFloorModule;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFloorPowerNodeChanged, UFloorPowerNodeComponent*, Node, bool, bPowered);

/**
 * 電源・スイッチ・電力コネクタ・消費設備のいずれか1つ。モジュール、またはモジュールに Attach した設備Actorに付ける。
 * 状態の書き換え（ON/OFF・給電）は AFloorStructureManager のみが行う（LF-TEC-002 と同じ方針）。
 * BP は IsPowered / OnPowerChanged を見て演出する（GR-13）。
 */
UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorPowerNodeComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFloorPowerNodeComponent();

	/** 区画内で一意なノードID（例: PS_C / PC_C_E / CONS_DOOR_CD） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power")
	FName NodeId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power")
	EFloorPowerNodeType NodeType = EFloorPowerNodeType::Consumer;

	/** Source / Switch の初期状態 (LF-PWR-002)。パズル初期化でこの値に戻る */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power",
		meta = (EditCondition = "NodeType == EFloorPowerNodeType::Source || NodeType == EFloorPowerNodeType::Switch"))
	bool bInitiallyOn = false;

	/** 同一モジュール内で配線されたノードID（双方向） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power")
	TArray<FName> InternalLinks;

	/**
	 * Connector のみ: 位置・法線を借りる通路接続口ID（同じモジュールの UFloorConnectorComponent）。
	 * 空ならこのコンポーネント自身の位置と Forward を使う。電力接続の判定自体は Power Graph が行う (LF-CON-004)。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power|Connector",
		meta = (EditCondition = "NodeType == EFloorPowerNodeType::Connector"))
	FName BoundConnectorId;

	/** Connector のみ: 同じ種別同士だけが接続する */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power|Connector",
		meta = (EditCondition = "NodeType == EFloorPowerNodeType::Connector"))
	FName PowerConnectorType = TEXT("Power");

	/** 給電状態が変わったとき（Consumer 以外でも通知する） */
	UPROPERTY(BlueprintAssignable, Category = "Power")
	FOnFloorPowerNodeChanged OnPowerChanged;

	/** Source / Switch の現在の ON/OFF */
	UFUNCTION(BlueprintPure, Category = "Power")
	bool IsOn() const { return bIsOn; }

	/** 給電されているか (LF-PWR-007) */
	UFUNCTION(BlueprintPure, Category = "Power")
	bool IsPowered() const { return bPowered; }

	/** 所属モジュール（自身の Owner か、Owner の Attach 先を辿って最初に見つかったモジュール） */
	AFloorModule* GetOwningModule() const;

	/** グラフ構築用の記述子を作る */
	FFloorPowerNodeDesc MakeDesc() const;

protected:
	virtual void OnRegister() override;

private:
	friend class AFloorStructureManager;
	void SetOnInternal(bool bNewOn) { bIsOn = bNewOn; }
	/** 変化があれば OnPowerChanged を発行する */
	void SetPoweredInternal(bool bNewPowered);

	UPROPERTY(VisibleInstanceOnly, Category = "Power")
	bool bIsOn = false;

	UPROPERTY(VisibleInstanceOnly, Category = "Power")
	bool bPowered = false;

	/** 初回登録時だけ bInitiallyOn を反映する（再登録で状態を戻さない） */
	bool bStateInitialized = false;
};
