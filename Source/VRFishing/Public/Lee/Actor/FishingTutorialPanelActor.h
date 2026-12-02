// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FishingTutorialPanelActor.generated.h"

class UFishingTutorialPanelWidget;
class USceneComponent;
class UUserWidget;
class UWidgetComponent;

/**
 * @brief レベルに置いて使うチュートリアルの世界空間パネル Actor（2026-12-02 追加）。
 * @note 根は独立した SceneComponent（PanelRoot）、その子に世界空間の WidgetComponent を持つ配置用 Actor。
 *       レベルで編集する Actor の Transform（位置・向き）は根へ入る。パネルの倍率 0.095 と 180 度の向きは
 *       子コンポーネント側の相対値として保持される（Actor を動かしても置き換わらない）。
 *       AFishingTutorialGameMode が開始時にこの Actor を探して実行時の Widget を載せる。
 *       複数置いたときの選択規則は GameMode 側が決める。
 *
 *       向き：Actor の +X 軸が「見る人から遠ざかる向き」。WidgetComponent は既定で 180 度 yaw して
 *       あるため、Actor の矢印をプレイヤーの正面方向へ向けるだけでパネルがプレイヤーを向く
 *       （GameMode の従来配置と同じ約束）。
 *
 *       エディタ預覧：WidgetClass（既定＝ネイティブのチュートリアル Widget。子 WBP に差し替え推奨）が
 *       レベルビューポートに描かれる。ネイティブクラスはルートを C++ で作るためエディタでは空白に
 *       なり、デザイナーでルートを持つ子 WBP だけが預覧される（NativePreConstruct で預覧サンプルを出す）。
 *       ゲーム開始時は GameMode がチュートリアルの Widget を載せるまでコンポーネントを隠す
 *       （預覧用の Widget にチュートリアルの中身は無いため）
 */
UCLASS(Blueprintable, placeable, Category = "Fishing|Tutorial")
class VRFISHING_API AFishingTutorialPanelActor : public AActor
{
	GENERATED_BODY()

public:
	/** @brief コンストラクタ。根の SceneComponent と、その子に世界空間の WidgetComponent を作り、衝突・フォーカスを無効化する */
	AFishingTutorialPanelActor(const FObjectInitializer& ObjectInitializer);

	/** @brief 開始時処理。GameMode がチュートリアルの Widget を載せるまで、預覧用の中身の無いコンポーネントを隠す（エディタでは呼ばれないため預覧は表示のまま） */
	virtual void BeginPlay() override;

	/** @brief 構築時処理。明るさの乗数を WidgetComponent の色乗算へ反映する（プロパティ編集で預覧が追従する） */
	virtual void OnConstruction(const FTransform& Transform) override;

	/**
	 * @brief 実行時の Widget を載せる（GameMode が生成したもの）。
	 * @param InWidget 載せる Widget（非 null ならコンポーネントを表示する／null は外して隠す。ただしエディタでは預覧を隠さない）
	 * @note 描画寸法・色乗算・Transform はレベルで編集された値をそのまま使う。GameMode は上書きしない
	 */
	void SetTutorialWidget(UUserWidget* InWidget);

	/** @brief チュートリアルの Widget が載っているか（BeginPlay で預覧を隠したあと、SetTutorialWidget で立つ） */
	bool HasTutorialWidget() const { return bTutorialWidgetAssigned; }

	/** @brief 根（レベルで編集する Actor の Transform はここへ入る） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tutorial|Panel")
	TObjectPtr<USceneComponent> PanelRoot = nullptr;

	/** @brief レベルで編集された描画寸法 [px]（GameMode が Widget の初期レイアウトに使う） */
	FVector2D GetDrawSize() const;

	/** @brief エディタ預覧用に設定された Widget クラス（WidgetComponent の WidgetClass。未設定なら null） */
	UClass* GetAuthoredWidgetClass() const;

	/** @brief この Actor 側の Widget クラスで GameMode の PanelWidgetClass を置き換えるか */
	bool ShouldUseOwnWidgetClass() const { return bUseOwnWidgetClass; }

	/** @brief このパネルの識別名（複数置いたときに GameMode の PreferredPanelActorId で選ぶ） */
	FName GetPanelId() const { return PanelId; }

	/** @brief チュートリアルで使う対象か（Off なら GameMode の候補に入れない。預覧やメモ用に置いておける） */
	bool IsEnabledForTutorial() const { return bEnabledForTutorial; }

	/** @brief 世界空間パネル */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tutorial|Panel")
	TObjectPtr<UWidgetComponent> PanelWidgetComponent = nullptr;

	/** @brief チュートリアルで使う対象か */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Panel")
	bool bEnabledForTutorial = true;

	/** @brief パネルの識別名。GameMode の PreferredPanelActorId と照合する（None でも使える。そのときは最近優先） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Panel")
	FName PanelId = NAME_None;

	/**
	 * @brief この Actor の Widget クラスで GameMode の PanelWidgetClass を置き換えるか
	 * @note 通常は false（GameMode が 1 つの Widget クラスを全パネルに載せる）。レベルごとに見た目を
	 *       変えたいときだけ true にする
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Panel")
	bool bUseOwnWidgetClass = false;

	/**
	 * @brief パネル全体の明るさの乗数（WidgetComponent の色乗算。全面ハイライトの白飛びを抑える。透過させないため Alpha は 1 固定）
	 * @note GameMode の従来配置と同じ既定値 0.5
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Panel", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrightnessMultiplier = 0.5f;

private:
	/** @brief チュートリアルの Widget が載っているか（表示切替の判定に使う。エディタの預覧では触らない） */
	bool bTutorialWidgetAssigned = false;
};
