// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/widget/TutorialPedalTrainerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"
#include "Styling/SlateBrush.h"

namespace
{
	/** @brief ソース座標系の外接矩形（原図スクリプトの機体＋クランク回転域。Widget のローカル寸法へ等倍で収めて中央合わせする） */
	const FVector2f SourceBoundsMin(200.0f, 238.0f);
	const FVector2f SourceBoundsMax(528.0f, 432.0f);

	// ==================== 機体ボディ（原図 machine_shell の polygon をそのまま写した頂点列・いずれも凸形） ====================

	/** @brief ボディの縁（側面の濃色ポリゴン） */
	const FVector2f BodyEdgePolygon[11] = {
		FVector2f(252.0f, 394.0f), FVector2f(256.0f, 337.0f), FVector2f(267.0f, 292.0f),
		FVector2f(286.0f, 267.0f), FVector2f(330.0f, 245.0f), FVector2f(381.0f, 251.0f),
		FVector2f(412.0f, 280.0f), FVector2f(435.0f, 348.0f), FVector2f(433.0f, 386.0f),
		FVector2f(406.0f, 399.0f), FVector2f(278.0f, 408.0f) };

	/** @brief ボディの正面（象牙色ポリゴン） */
	const FVector2f BodyFacePolygon[12] = {
		FVector2f(250.0f, 386.0f), FVector2f(252.0f, 335.0f), FVector2f(264.0f, 293.0f),
		FVector2f(283.0f, 269.0f), FVector2f(321.0f, 250.0f), FVector2f(358.0f, 259.0f),
		FVector2f(382.0f, 288.0f), FVector2f(399.0f, 341.0f), FVector2f(397.0f, 385.0f),
		FVector2f(379.0f, 400.0f), FVector2f(274.0f, 405.0f), FVector2f(255.0f, 397.0f) };

	/** @brief 表示窓（暗色ポリゴン） */
	const FVector2f ConsolePolygon[9] = {
		FVector2f(290.0f, 270.0f), FVector2f(322.0f, 251.0f), FVector2f(374.0f, 251.0f),
		FVector2f(399.0f, 272.0f), FVector2f(409.0f, 297.0f), FVector2f(383.0f, 308.0f),
		FVector2f(344.0f, 303.0f), FVector2f(315.0f, 289.0f), FVector2f(278.0f, 285.0f) };

	/** @brief 表示窓の上部の縁取り */
	const FVector2f ConsoleHighlightPolygon[6] = {
		FVector2f(293.0f, 266.0f), FVector2f(322.0f, 249.0f), FVector2f(373.0f, 248.0f),
		FVector2f(395.0f, 263.0f), FVector2f(379.0f, 277.0f), FVector2f(323.0f, 278.0f) };

	/** @brief 表示窓の小窓（黄緑の差し色） */
	const FVector2f ConsoleAccentPolygon[5] = {
		FVector2f(311.0f, 259.0f), FVector2f(337.0f, 253.0f), FVector2f(362.0f, 255.0f),
		FVector2f(354.0f, 266.0f), FVector2f(316.0f, 267.0f) };

	/** @brief 小窓の光の線（両端点） */
	const FVector2f ConsoleAccentLinePoints[2] = {
		FVector2f(322.0f, 261.0f), FVector2f(345.0f, 259.0f) };
	constexpr float ConsoleAccentLineThickness = 2.0f;

	/** @brief 小窓の LED ドット（中心と半径） */
	const FVector2f ConsoleLedCenter(372.0f, 270.0f);
	const FVector2f ConsoleLedRadius(3.0f, 3.0f);

	/** @brief ボディの飾り弧（原図 arc bbox (267,309)-(388,397)・24〜129 度） */
	const FVector2f BodyStripeCenter(327.5f, 353.0f);
	const FVector2f BodyStripeRadius(60.5f, 44.0f);
	constexpr float BodyStripeStartAngleDeg = 24.0f;
	constexpr float BodyStripeEndAngleDeg = 129.0f;
	constexpr float BodyStripeThickness = 3.0f;

	/** @brief つまみ（表示窓の左下の操作ノブ） */
	const FVector2f KnobOuterCenter(277.0f, 323.0f);
	const FVector2f KnobOuterRadius(16.0f, 19.0f);
	const FVector2f KnobInnerCenter(274.0f, 323.0f);
	const FVector2f KnobInnerRadius(14.0f, 17.0f);
	const FVector2f KnobHighlightPoints[2] = { FVector2f(269.0f, 315.0f), FVector2f(277.0f, 311.0f) };
	constexpr float KnobOutlineThickness = 2.0f;
	constexpr float KnobHighlightThickness = 2.0f;

	/** @brief 機体側のハブ（手前クランクの根元の金具） */
	const FVector2f BodyHubCenter(360.0f, 341.0f);
	const FVector2f BodyHubOuterRadius(22.0f, 20.0f);
	const FVector2f BodyHubInnerRadius(15.0f, 14.0f);
	constexpr float BodyHubOutlineThickness = 2.0f;

	/** @brief 地面影と支持脚（原図 machine_shell の寸法どおり） */
	const FVector2f GroundShadowCenter(364.0f, 417.0f);
	const FVector2f GroundShadowRadius(164.0f, 15.0f);
	const FVector2f LeftSupportPoints[3] = {
		FVector2f(274.0f, 392.0f), FVector2f(230.0f, 413.0f), FVector2f(315.0f, 418.0f) };
	const FVector2f LeftFootCenter(230.0f, 413.0f);
	const FVector2f LeftFootRadius(16.0f, 11.0f);
	const FVector2f RightSupportPoints[3] = {
		FVector2f(397.0f, 381.0f), FVector2f(440.0f, 388.0f), FVector2f(475.0f, 394.0f) };
	const FVector2f RightFootCenter(475.0f, 394.0f);
	const FVector2f RightFootRadius(17.0f, 11.0f);
	constexpr float LeftSupportThickness = 18.0f;
	constexpr float RightSupportThickness = 20.0f;

	/** @brief ペダルの細部（踏み面の線・反射板。ペダル中心からの相対寸法・原図準拠） */
	constexpr float PedalTreadThickness = 2.0f;
	constexpr float PedalTreadSideInset = 10.0f;
	constexpr float PedalTreadUpOffset = 2.0f;
	constexpr float PedalReflectorRadius = 3.0f;
	constexpr float PedalReflectorEndInset = 7.0f;
	constexpr float PedalOutlineInset = 1.0f;

	/** @brief 楕円の塗り分割数と弧の補間分割数（滑らかさと頂点数の兼ね合い） */
	constexpr int32 EllipseSegmentCount = 24;
	constexpr int32 ArcSegmentCount = 20;

	/**
	 * @brief 順序を保ちながら機体を描く小さなペインタ（塗り＝MakeCustomVerts・線＝MakeLines）。
	 * @note 線を描く前に塗りを吐き出し、描画要素 1 本ごとにレイヤーを進める。
	 *       同じ層の要素は描画バッチの順に入れ替わり得るため、遠ペダル → 機体 → 近曲柄の
	 *       前後関係を層で固定する（2026-12-01 修正）。
	 *       塗りはすべて凸形の重心 fan（凹形は作らない＝必要なら作図時に対象を分割する）で、白 Brush への色乗算
	 */
	struct FTrainerPainter
	{
		FSlateWindowElementList& OutDrawElements;
		const FGeometry& Geometry;
		int32 LayerId;
		const FSlateBrush* WhiteBrush;
		FVector2f LocalCenter;
		FVector2f SourceCenter;
		float Scale;
		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Indexes;

		/** @brief ソース座標 → Widget ローカル座標 */
		FVector2f SourceToLocal(const FVector2f& SourcePoint) const
		{
			return FVector2f(LocalCenter + (SourcePoint - SourceCenter) * Scale);
		}

		/** @brief 蓄積した塗りを 1 要素として吐き出し、使った層を進める（三角形が無いときは何もしない） */
		void FlushFills()
		{
			if (Indexes.Num() > 0)
			{
				FSlateDrawElement::MakeCustomVerts(OutDrawElements, LayerId, WhiteBrush->GetRenderingResource(), Verts, Indexes, nullptr, 0, 0);
				++LayerId;
			}
			Verts.Reset();
			Indexes.Reset();
		}

		/** @brief 凸ポリゴン（ソース座標の頂点列）を重心 fan で塗る */
		void FillConvex(const TArray<FVector2f>& SourceRing, const FLinearColor& Color)
		{
			if (Color.A <= 0.0f || SourceRing.Num() < 3)
			{
				return;
			}

			FVector2f Centroid = SourceRing[0];
			for (int32 Index = 1; Index < SourceRing.Num(); ++Index)
			{
				Centroid += SourceRing[Index];
			}
			Centroid /= static_cast<float>(SourceRing.Num());

			const FColor VertexColor = Color.ToFColor(false);
			const int32 CenterIndex = Verts.AddZeroed(1);
			Verts[CenterIndex].Position = FVector2f(Geometry.LocalToAbsolute(FVector2D(SourceToLocal(Centroid))));
			Verts[CenterIndex].Color = VertexColor;
			for (const FVector2f& SourcePoint : SourceRing)
			{
				const int32 NewIndex = Verts.AddZeroed(1);
				Verts[NewIndex].Position = FVector2f(Geometry.LocalToAbsolute(FVector2D(SourceToLocal(SourcePoint))));
				Verts[NewIndex].Color = VertexColor;
			}

			const int32 RingCount = SourceRing.Num();
			for (int32 Index = 1; Index <= RingCount; ++Index)
			{
				// 頂点は蓄積配列（バッチ共用）へ追加した絶対番号で指す。
				// ローカル番号 1..RingCount のままだと 2 個目以降のポリゴンが他の形状を参照して壊れる
				Indexes.Add(CenterIndex);
				Indexes.Add(CenterIndex + Index);
				Indexes.Add(CenterIndex + (Index < RingCount ? Index + 1 : 1));
			}
		}

		/** @brief 楕円周の頂点列（ソース座標）を作る。塗りと輪郭の閉ループの共通用 */
		TArray<FVector2f> MakeEllipseRing(const FVector2f& SourceEllipseCenter, const FVector2f& SourceEllipseRadius) const
		{
			TArray<FVector2f> Ring;
			Ring.Reserve(EllipseSegmentCount);
			for (int32 Index = 0; Index < EllipseSegmentCount; ++Index)
			{
				const float AngleRad = 2.0f * PI * static_cast<float>(Index) / static_cast<float>(EllipseSegmentCount);
				Ring.Add(SourceEllipseCenter + FVector2f(FMath::Cos(AngleRad) * SourceEllipseRadius.X, FMath::Sin(AngleRad) * SourceEllipseRadius.Y));
			}
			return Ring;
		}

		/** @brief 楕円を塗る（中心・半径ともソース座標） */
		void FillEllipse(const FVector2f& SourceEllipseCenter, const FVector2f& SourceEllipseRadius, const FLinearColor& Color)
		{
			if (Color.A <= 0.0f || SourceEllipseRadius.X <= 0.0f || SourceEllipseRadius.Y <= 0.0f)
			{
				return;
			}
			FillConvex(MakeEllipseRing(SourceEllipseCenter, SourceEllipseRadius), Color);
		}

		/** @brief 線（折れ線・閉ループ可）。太さはソース座標で渡し、内部で等倍する */
		void Stroke(const TArray<FVector2f>& SourcePoints, const FLinearColor& Color, float SourceThickness, bool bClosedLoop = false)
		{
			FlushFills();
			if (Color.A <= 0.0f || SourceThickness <= 0.0f || SourcePoints.Num() < 2)
			{
				return;
			}

			TArray<FVector2f> LocalPoints;
			LocalPoints.Reserve(SourcePoints.Num() + (bClosedLoop ? 1 : 0));
			for (const FVector2f& SourcePoint : SourcePoints)
			{
				LocalPoints.Add(SourceToLocal(SourcePoint));
			}
			if (bClosedLoop)
			{
				// 自身の要素への参照を Add へ渡さない（再確保時に不正参照になるため、先に複製して渡す）
				const FVector2f FirstPoint = LocalPoints[0];
				LocalPoints.Add(FirstPoint);
			}
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(), LocalPoints, ESlateDrawEffect::None, Color, true, SourceThickness * Scale);
			// 有効な筆跡を 1 本描いたごとに層を進める（次の要素を確実に手前へ置く）
			++LayerId;
		}
	};

	/** @brief 2 点の線分の頂点列を作る（Stroke へ渡すだけの小ヘルパ） */
	TArray<FVector2f> MakeTwoPoints(const FVector2f& InStart, const FVector2f& InEnd)
	{
		TArray<FVector2f> Points;
		Points.Add(InStart);
		Points.Add(InEnd);
		return Points;
	}

	/**
	 * @brief ペダル（本体＋輪郭＋踏み面＋反射板）を描く。
	 * @param InPainter ペインタ
	 * @param InPedalPoint クランク先端点（ソース座標）
	 * @param InSize 本体の寸法（ソース座標）
	 * @param InCenterOffset 先端点から本体中心までのずれ（ソース座標）
	 * @param InCornerTrim 角の切り落とし量（ソース座標）
	 * @param InFillColor 本体の塗り色
	 * @param InOutlineColor 本体の輪郭色
	 * @param InOutlineThickness 本体の輪郭の線幅（ソース座標）
	 * @param InTreadColor 踏み面の線の色
	 * @param InReflectorColor 反射板ドットの色
	 */
	void AppendPedal(FTrainerPainter& InPainter, const FVector2f& InPedalPoint, const FVector2f& InSize,
		const FVector2f& InCenterOffset, float InCornerTrim, const FLinearColor& InFillColor,
		const FLinearColor& InOutlineColor, float InOutlineThickness,
		const FLinearColor& InTreadColor, const FLinearColor& InReflectorColor)
	{
		const FVector2f PedalCenter = InPedalPoint + InCenterOffset;
		const FVector2f HalfSize = InSize * 0.5f;

		// 角を切り落とした 8 角形（原図の角丸矩形の近似・凸形）
		const float Trim = FMath::Clamp(InCornerTrim, 0.0f, FMath::Min(HalfSize.X, HalfSize.Y));
		TArray<FVector2f> Ring;
		Ring.Reserve(8);
		Ring.Add(PedalCenter + FVector2f(-HalfSize.X + Trim, -HalfSize.Y));
		Ring.Add(PedalCenter + FVector2f( HalfSize.X - Trim, -HalfSize.Y));
		Ring.Add(PedalCenter + FVector2f( HalfSize.X, -HalfSize.Y + Trim));
		Ring.Add(PedalCenter + FVector2f( HalfSize.X,  HalfSize.Y - Trim));
		Ring.Add(PedalCenter + FVector2f( HalfSize.X - Trim,  HalfSize.Y));
		Ring.Add(PedalCenter + FVector2f(-HalfSize.X + Trim,  HalfSize.Y));
		Ring.Add(PedalCenter + FVector2f(-HalfSize.X,  HalfSize.Y - Trim));
		Ring.Add(PedalCenter + FVector2f(-HalfSize.X, -HalfSize.Y + Trim));
		InPainter.FillConvex(Ring, InFillColor);

		// 輪郭は塗りより少し内側へ引く（原図の角丸枠の線の代替）
		if (InOutlineColor.A > 0.0f && InOutlineThickness > 0.0f)
		{
			TArray<FVector2f> OutlineRing = Ring;
			for (FVector2f& Point : OutlineRing)
			{
				const FVector2f TowardCenter = (PedalCenter - Point).GetSafeNormal();
				Point += TowardCenter * PedalOutlineInset;
			}
			InPainter.Stroke(OutlineRing, InOutlineColor, InOutlineThickness, true);
		}

		// 踏み面の線（本体の中央より少し上・両端は本体の縁より内側）
		if (InTreadColor.A > 0.0f)
		{
			const float TreadHalfLength = FMath::Max(HalfSize.X - PedalTreadSideInset, 1.0f);
			InPainter.Stroke(MakeTwoPoints(
				PedalCenter + FVector2f(-TreadHalfLength, -PedalTreadUpOffset),
				PedalCenter + FVector2f( TreadHalfLength, -PedalTreadUpOffset)),
				InTreadColor, PedalTreadThickness);
		}

		// 反射板ドット（本体の右端の内側）
		if (InReflectorColor.A > 0.0f)
		{
			const FVector2f ReflectorCenter = PedalCenter + FVector2f(FMath::Max(HalfSize.X - PedalReflectorEndInset, 1.0f), 0.0f);
			InPainter.FillEllipse(ReflectorCenter, FVector2f(PedalReflectorRadius, PedalReflectorRadius), InReflectorColor);
		}
	}

	/**
	 * @brief ストラップ（足固定帯の楕円弧）を描く。
	 * @param InPedalPoint クランク先端点（ソース座標）
	 * @param InCenterOffset 先端点から弧の中心までのずれ（ソース座標）
	 * @param InRadius 弧の楕円半径（ソース座標）
	 * @param InStartAngleDeg 始角 [度]（0=右・時計回り正）
	 * @param InEndAngleDeg 終角 [度]
	 * @param InColor 線の色
	 * @param InThickness 線幅（ソース座標）
	 */
	void AppendStrap(FTrainerPainter& InPainter, const FVector2f& InPedalPoint, const FVector2f& InCenterOffset,
		const FVector2f& InRadius, float InStartAngleDeg, float InEndAngleDeg, const FLinearColor& InColor, float InThickness)
	{
		if (InColor.A <= 0.0f || InThickness <= 0.0f)
		{
			return;
		}

		const FVector2f StrapCenter = InPedalPoint + InCenterOffset;
		TArray<FVector2f> Points;
		Points.Reserve(ArcSegmentCount + 1);
		for (int32 Index = 0; Index <= ArcSegmentCount; ++Index)
		{
			const float AngleDeg = InStartAngleDeg + (InEndAngleDeg - InStartAngleDeg) * static_cast<float>(Index) / static_cast<float>(ArcSegmentCount);
			const float AngleRad = FMath::DegreesToRadians(AngleDeg);
			Points.Add(StrapCenter + FVector2f(FMath::Cos(AngleRad) * InRadius.X, FMath::Sin(AngleRad) * InRadius.Y));
		}
		InPainter.Stroke(Points, InColor, InThickness);
	}
}

// ==================== UTutorialPedalTrainerWidget ====================

UTutorialPedalTrainerWidget::UTutorialPedalTrainerWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTutorialPedalTrainerWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 根が無い Widget は描画されないため、子を持たないキャンバスを置く
	EnsureRootCanvas();
}

TSharedRef<SWidget> UTutorialPedalTrainerWidget::RebuildWidget()
{
	// エディタの預覧では有効な PlayerContext が無く NativeOnInitialized が呼ばれない。
	// Super が根を読む前に根を保証する（冪等。ゲーム中は NativeOnInitialized 済みで何もしない）
	if (!WidgetTree)
	{
		Initialize();
	}
	EnsureRootCanvas();
	return Super::RebuildWidget();
}

void UTutorialPedalTrainerWidget::EnsureRootCanvas()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PedalTrainerRoot"));
	}
}

void UTutorialPedalTrainerWidget::SetRotationInput(float InRPM, bool bInForward, bool bInActive)
{
	TargetDisplayRPM = FMath::Max(InRPM, 0.0f);
	bTargetForward = bInForward;
	bTargetActive = bInActive;
}

void UTutorialPedalTrainerWidget::ResetRotation()
{
	TargetDisplayRPM = 0.0f;
	bTargetActive = false;
	DisplaySignedRPM = 0.0;
}

void UTutorialPedalTrainerWidget::AdvanceAnimation(float InDeltaTime)
{
	const float DeltaSeconds = FMath::Max(InDeltaTime, 0.0f);

	// 目標速度（Active=false の間は 0 へ寄せる＝入力の鮮度が切れたら減衰して停止する）
	const float SignedTargetRPM = bTargetActive
		? ((bTargetForward ? 1.0f : -1.0f) * TargetDisplayRPM)
		: 0.0f;
	DisplaySignedRPM += (static_cast<double>(SignedTargetRPM) - DisplaySignedRPM)
		* static_cast<double>(FMath::Clamp(DeltaSeconds * RpmSmoothingRate, 0.0f, 1.0f));
	if (SignedTargetRPM == 0.0f && FMath::Abs(DisplaySignedRPM) < 0.3)
	{
		DisplaySignedRPM = 0.0;
	}

	if (DeltaSeconds > 0.0f && DisplaySignedRPM != 0.0)
	{
		// 正転（符号 +）はクランク角を進める＝画面上側のペダルが右へ動く（原図 crank_point と同一写像）。
		// 1 フレームあたりの回転角＝RPM/60 × 2π × フレーム秒（2026-12-01 修正: フレーム秒の掛け忘れ）
		CrankAngleRad += DisplaySignedRPM / 60.0 * 2.0 * PI * static_cast<double>(DeltaSeconds);
		// 角は無限に増えるため 1 回転へ折り返す（sin/cos の精度を保つ）
		CrankAngleRad = FMath::Fmod(CrankAngleRad, 2.0 * PI);
		if (CrankAngleRad < 0.0)
		{
			CrankAngleRad += 2.0 * PI;
		}
	}
}

int32 UTutorialPedalTrainerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FSlateBrush* WhiteBrush = FAppStyle::GetBrush(TEXT("WhiteBrush"));
	if (!WhiteBrush)
	{
		return BaseLayer;
	}

	// ソース座標系をローカル寸法へ等倍で収める（縦横の小さいほうに合わせる＝レターボックス中央合わせ）
	const FVector2f LocalSize = AllottedGeometry.GetLocalSize();
	const FVector2f SourceSpan = SourceBoundsMax - SourceBoundsMin;
	const float DrawScale = FMath::Min(
		LocalSize.X / FMath::Max(SourceSpan.X, 1.0f),
		LocalSize.Y / FMath::Max(SourceSpan.Y, 1.0f));

	FTrainerPainter Painter{
		OutDrawElements,
		AllottedGeometry,
		BaseLayer,
		WhiteBrush,
		LocalSize * 0.5f,
		(SourceBoundsMin + SourceBoundsMax) * 0.5f,
		DrawScale };

	// --- クランク先端（正転＝角度を進める。奥クランクは 180 度の逆位相） ---
	const float CrankCos = FMath::Cos(static_cast<float>(CrankAngleRad));
	const float CrankSin = FMath::Sin(static_cast<float>(CrankAngleRad));
	const FVector2f NearHubSource(NearHubSourcePosition);
	const FVector2f FarHubSource(FarHubSourcePosition);
	const FVector2f CrankOffset(CrankCos * CrankEllipticRadius.X, CrankSin * CrankEllipticRadius.Y);
	const FVector2f NearPedalPoint = NearHubSource + CrankOffset;
	const FVector2f FarPedalPoint = FarHubSource - CrankOffset;

	// --- 1) 奥側：クランク腕 → ペダル → ストラップ（機体ボディの下に重なる） ---
	Painter.Stroke(MakeTwoPoints(FarHubSource, FarPedalPoint), FarCrankColor, FarCrankThickness);
	AppendPedal(Painter, FarPedalPoint, FVector2f(PedalSize), FVector2f(PedalCenterOffset), PedalCornerTrim,
		FarPedalColor, PedalOutlineColor, PedalOutlineThickness, PedalTreadLineColor, PedalReflectorColor);
	AppendStrap(Painter, FarPedalPoint, FVector2f(StrapCenterOffset), FVector2f(StrapEllipticRadius),
		StrapStartAngleDeg, StrapEndAngleDeg, FarStrapColor, FarStrapThickness);

	// --- 2) 機体ボディ（原図 machine_shell と同じ順） ---
	Painter.FillEllipse(GroundShadowCenter, GroundShadowRadius, GroundShadowColor);
	Painter.Stroke(TArray<FVector2f>(LeftSupportPoints, 3), SupportLegNearColor, LeftSupportThickness);
	Painter.FillEllipse(LeftFootCenter, LeftFootRadius, SupportFootNearColor);
	Painter.Stroke(TArray<FVector2f>(RightSupportPoints, 3), SupportLegFarColor, RightSupportThickness);
	Painter.FillEllipse(RightFootCenter, RightFootRadius, SupportFootFarColor);

	Painter.FillConvex(TArray<FVector2f>(BodyEdgePolygon, 11), BodyEdgeColor);
	Painter.FillConvex(TArray<FVector2f>(BodyFacePolygon, 12), BodyFaceColor);
	Painter.FillConvex(TArray<FVector2f>(ConsolePolygon, 9), ConsoleColor);
	Painter.FillConvex(TArray<FVector2f>(ConsoleHighlightPolygon, 6), ConsoleHighlightColor);
	Painter.FillConvex(TArray<FVector2f>(ConsoleAccentPolygon, 5), ConsoleAccentColor);
	Painter.Stroke(TArray<FVector2f>(ConsoleAccentLinePoints, 2), ConsoleAccentLineColor, ConsoleAccentLineThickness);
	Painter.FillEllipse(ConsoleLedCenter, ConsoleLedRadius, ConsoleLedColor);

	// ボディの飾り弧
	{
		TArray<FVector2f> StripePoints;
		StripePoints.Reserve(ArcSegmentCount + 1);
		for (int32 Index = 0; Index <= ArcSegmentCount; ++Index)
		{
			const float AngleDeg = BodyStripeStartAngleDeg + (BodyStripeEndAngleDeg - BodyStripeStartAngleDeg) * static_cast<float>(Index) / static_cast<float>(ArcSegmentCount);
			const float AngleRad = FMath::DegreesToRadians(AngleDeg);
			StripePoints.Add(BodyStripeCenter + FVector2f(FMath::Cos(AngleRad) * BodyStripeRadius.X, FMath::Sin(AngleRad) * BodyStripeRadius.Y));
		}
		Painter.Stroke(StripePoints, BodyStripeColor, BodyStripeThickness);
	}

	// つまみ（外側 → 内側 → 輪郭 → 光の線）
	Painter.FillEllipse(KnobOuterCenter, KnobOuterRadius, KnobOuterColor);
	Painter.FillEllipse(KnobInnerCenter, KnobInnerRadius, KnobInnerColor);
	Painter.Stroke(Painter.MakeEllipseRing(KnobInnerCenter, KnobInnerRadius), KnobOutlineColor, KnobOutlineThickness, true);
	Painter.Stroke(TArray<FVector2f>(KnobHighlightPoints, 2), KnobHighlightColor, KnobHighlightThickness);

	// 機体側ハブ（外側 → 内側 → 輪郭）
	Painter.FillEllipse(BodyHubCenter, BodyHubOuterRadius, HubOuterColor);
	Painter.FillEllipse(BodyHubCenter, BodyHubInnerRadius, HubInnerColor);
	Painter.Stroke(Painter.MakeEllipseRing(BodyHubCenter, BodyHubInnerRadius), HubOutlineColor, BodyHubOutlineThickness, true);

	// --- 3) 手前側：クランク腕 → ペダル → ストラップ → ハブ上蓋 ---
	Painter.Stroke(MakeTwoPoints(NearHubSource, NearPedalPoint), NearCrankColor, NearCrankThickness);
	AppendPedal(Painter, NearPedalPoint, FVector2f(PedalSize), FVector2f(PedalCenterOffset), PedalCornerTrim,
		NearPedalColor, PedalOutlineColor, PedalOutlineThickness, PedalTreadLineColor, PedalReflectorColor);
	AppendStrap(Painter, NearPedalPoint, FVector2f(StrapCenterOffset), FVector2f(StrapEllipticRadius),
		StrapStartAngleDeg, StrapEndAngleDeg, NearStrapColor, NearStrapThickness);
	Painter.FillEllipse(NearHubSource, FVector2f(HubCapEllipticRadius), HubCapColor);
	Painter.Stroke(Painter.MakeEllipseRing(NearHubSource, FVector2f(HubCapEllipticRadius)), HubCapOutlineColor, HubCapOutlineThickness, true);

	Painter.FlushFills();
	// 使い切った全描画層を覆う値（＝次に使える層）を返す。わずかな余分は許容する（2026-12-01 修正）
	return Painter.LayerId;
}
