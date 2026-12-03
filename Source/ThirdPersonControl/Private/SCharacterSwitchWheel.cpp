#include "SCharacterSwitchWheel.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "CharacterSwitchWheel"

namespace
{
	constexpr float OpenSeconds = 0.12f;
	constexpr float Deadzone = 24.0f;
	constexpr float HubRadius = 76.0f;
	constexpr float InnerRadius = 98.0f;
	constexpr float OuterRadius = 238.0f;
	constexpr float TileGapDegrees = 3.0f;

	const FKey NumberKeys[] = {
		EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
		EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine
	};

	FVector2D DirectionAt(float AngleDegrees)
	{
		const float Radians = FMath::DegreesToRadians(AngleDegrees);
		return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
	}
}

void SCharacterSwitchWheel::Construct(const FArguments& InArgs)
{
	bCanSupportFocus = true;
	Options = InArgs._Options;
	ActiveIndex = InArgs._ActiveIndex;
	HighlightedIndex = InArgs._HighlightedIndex;
	OnHighlightChanged = InArgs._OnHighlightChanged;
	OnConfirmSelection = InArgs._OnConfirmSelection;
	OnCancel = InArgs._OnCancel;
	OnSwitchKeyReleased = InArgs._OnSwitchKeyReleased;
	HoverAlphas.Init(0.0f, Options.Num());
	SlowMotionLabel = FText::Format(LOCTEXT("SlowMotion", "{0}x 慢动作"), FText::AsNumber(InArgs._TimeDilation));
	for (int32 Index = 0; Index < FMath::Min(Options.Num(), static_cast<int32>(UE_ARRAY_COUNT(NumberKeys))); ++Index)
	{
		HotkeyLabels.Add(FText::AsCultureInvariant(FString::Printf(TEXT("[%d]"), Index + 1)));
	}
	if (HoverAlphas.IsValidIndex(HighlightedIndex))
	{
		HoverAlphas[HighlightedIndex] = 1.0f;
		PointerAngle = SlotAngle(HighlightedIndex);
	}
	SetVisibility(EVisibility::Visible);
}

void SCharacterSwitchWheel::TickUnscaled(float RealDeltaTime)
{
	OpenElapsed = FMath::Min(OpenElapsed + RealDeltaTime, OpenSeconds);
	const float Remaining = 1.0f - OpenElapsed / OpenSeconds;
	OpenAlpha = 1.0f - Remaining * Remaining * Remaining;

	const float HoverBlend = 1.0f - FMath::Exp(-RealDeltaTime * 22.0f);
	for (int32 Index = 0; Index < HoverAlphas.Num(); ++Index)
	{
		HoverAlphas[Index] = FMath::Lerp(HoverAlphas[Index], Index == HighlightedIndex ? 1.0f : 0.0f, HoverBlend);
	}
	if (Options.IsValidIndex(HighlightedIndex))
	{
		const float Delta = FMath::FindDeltaAngleDegrees(PointerAngle, SlotAngle(HighlightedIndex));
		PointerAngle = FRotator3f::NormalizeAxis(PointerAngle + Delta * HoverBlend);
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SCharacterSwitchWheel::SetActiveIndex(int32 Index)
{
	ActiveIndex = Index;
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SCharacterSwitchWheel::SetHighlightedIndex(int32 Index)
{
	if (Options.IsValidIndex(Index))
	{
		HighlightedIndex = Index;
	}
}

void SCharacterSwitchWheel::SetTapToggleMode(bool bEnabled)
{
	bTapToggleMode = bEnabled;
}

float SCharacterSwitchWheel::SlotAngle(int32 Index) const
{
	if (Options.Num() == 2)
	{
		return Index == 0 ? 180.0f : 0.0f;
	}
	return -90.0f + 360.0f * Index / FMath::Max(1, Options.Num());
}

void SCharacterSwitchWheel::Highlight(int32 Index)
{
	if (Options.IsValidIndex(Index) && Index != HighlightedIndex)
	{
		SetHighlightedIndex(Index);
		if (OnHighlightChanged)
		{
			OnHighlightChanged(Index);
		}
	}
}

void SCharacterSwitchWheel::Cycle(int32 Direction)
{
	const int32 Count = Options.Num();
	if (Count > 0)
	{
		Highlight((HighlightedIndex + Direction + Count) % Count);
	}
}

FReply SCharacterSwitchWheel::Confirm()
{
	if (Options.IsValidIndex(HighlightedIndex) && OnConfirmSelection)
	{
		OnConfirmSelection(HighlightedIndex);
	}
	return FReply::Handled();
}

FReply SCharacterSwitchWheel::Cancel()
{
	if (OnCancel)
	{
		OnCancel();
	}
	return FReply::Handled();
}

FReply SCharacterSwitchWheel::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Position(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	const FVector2f Offset = Position - FVector2f(MyGeometry.GetLocalSize()) * 0.5f;
	if (Options.Num() > 0 && Offset.SizeSquared() > FMath::Square(Deadzone))
	{
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X));
		const float Step = 360.0f / Options.Num();
		Highlight(FMath::FloorToInt(FRotator3f::ClampAxis(Angle - SlotAngle(0) + Step * 0.5f) / Step) % Options.Num());
	}
	return FReply::Handled();
}

FReply SCharacterSwitchWheel::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetWheelDelta() != 0.0f)
	{
		Cycle(MouseEvent.GetWheelDelta() > 0.0f ? -1 : 1);
	}
	return FReply::Handled();
}

FReply SCharacterSwitchWheel::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		return Confirm();
	}
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		return Cancel();
	}
	return FReply::Unhandled();
}

FReply SCharacterSwitchWheel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		return Cancel();
	}
	if (Key == EKeys::Tab)
	{
		return bTapToggleMode && !KeyEvent.IsRepeat() ? Confirm() : FReply::Handled();
	}
	if (Key == EKeys::A || Key == EKeys::Left || Key == EKeys::Q)
	{
		Cycle(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::D || Key == EKeys::Right || Key == EKeys::E)
	{
		Cycle(1);
		return FReply::Handled();
	}
	if (!KeyEvent.IsRepeat())
	{
		if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
		{
			return Confirm();
		}
		for (int32 Index = 0; Index < HotkeyLabels.Num(); ++Index)
		{
			if (Key == NumberKeys[Index])
			{
				Highlight(Index);
				return Confirm();
			}
		}
	}
	return FReply::Unhandled();
}

FReply SCharacterSwitchWheel::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	if (KeyEvent.GetKey() == EKeys::Tab && OnSwitchKeyReleased)
	{
		OnSwitchKeyReleased();
	}
	// Let the viewport also clear its physical key state.
	return FReply::Unhandled();
}

int32 SCharacterSwitchWheel::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (OpenAlpha <= 0.0f || Options.IsEmpty())
	{
		return LayerId;
	}

	const FVector2D Size{FVector2f(AllottedGeometry.GetLocalSize())};
	const FVector2D Center = Size * 0.5;
	const float LayoutScale = static_cast<float>(FMath::Max(0.01, FMath::Min3(Size.X / 640.0, Size.Y / 640.0, 1.15)));
	const float WheelScale = LayoutScale * FMath::Lerp(0.92f, 1.0f, OpenAlpha);
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	FSlateRenderer& Renderer = *FSlateApplication::Get().GetRenderer();
	const FSlateResourceHandle Resource = Renderer.GetResourceHandle(*WhiteBrush);
	const auto FontMeasure = Renderer.GetFontMeasureService();
	const FSlateRenderTransform& RenderTransform = AllottedGeometry.GetAccumulatedRenderTransform();

	const auto Fade = [this](FLinearColor Color)
	{
		Color.A *= OpenAlpha;
		return Color;
	};
	const auto PaintGeometryAt = [&](const FVector2D& Position, const FVector2D& Dimensions, float Scale)
	{
		return AllottedGeometry.ToPaintGeometry(FVector2f(Dimensions), FSlateLayoutTransform(Scale, FVector2f(Position)));
	};
	const auto DrawBox = [&](int32 Layer, const FVector2D& Position, const FVector2D& Dimensions, FLinearColor Color)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, PaintGeometryAt(Position, Dimensions, 1.0f),
			WhiteBrush, ESlateDrawEffect::None, Fade(Color));
	};
	const auto DrawBand = [&](int32 Layer, float Inner, float Outer, float Start, float Sweep,
		FLinearColor InnerColor, FLinearColor OuterColor)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Abs(Sweep) / 3.75f));
		const FColor VertexInnerColor = Fade(InnerColor).ToFColorSRGB();
		const FColor VertexOuterColor = Fade(OuterColor).ToFColorSRGB();
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		Vertices.Reserve((Steps + 1) * 2);
		Indices.Reserve(Steps * 6);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FVector2D Direction = DirectionAt(Start + Sweep * Step / Steps) * WheelScale;
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RenderTransform,
				FVector2f(Center + Direction * Inner), FVector2f(0.5f, 0.5f), VertexInnerColor));
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RenderTransform,
				FVector2f(Center + Direction * Outer), FVector2f(0.5f, 0.5f), VertexOuterColor));
			if (Step > 0)
			{
				const SlateIndex InnerIndex = static_cast<SlateIndex>((Step - 1) * 2);
				const SlateIndex OuterIndex = InnerIndex + 1;
				const SlateIndex NextInner = InnerIndex + 2;
				const SlateIndex NextOuter = InnerIndex + 3;
				Indices.Append({InnerIndex, OuterIndex, NextOuter, InnerIndex, NextOuter, NextInner});
			}
		}
		FSlateDrawElement::MakeCustomVerts(OutDrawElements, Layer, Resource, Vertices, Indices, nullptr, 0, 0);
	};
	const auto DrawText = [&](int32 Layer, const FVector2D& Position, const FText& Text, const FSlateFontInfo& Font,
		FLinearColor Color)
	{
		const FVector2D Measured{FVector2f(FontMeasure->Measure(Text, Font))};
		const FVector2D TopLeft = Position - Measured * (WheelScale * 0.5);
		FSlateDrawElement::MakeText(OutDrawElements, Layer, PaintGeometryAt(TopLeft, Measured, WheelScale),
			Text, Font, ESlateDrawEffect::None, Fade(Color));
	};

	const FLinearColor Ink(0.86f, 0.93f, 1.0f);
	const FLinearColor Muted(0.43f, 0.55f, 0.64f);
	const FLinearColor Highlight = Options.IsValidIndex(HighlightedIndex) ? Options[HighlightedIndex].AccentColor : Ink;
	const FSlateFontInfo NameFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 23.0f);
	const FSlateFontInfo HubFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18.0f);
	const FSlateFontInfo CaptionFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12.0f);
	const FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11.0f);

	DrawBox(LayerId, FVector2D::ZeroVector, Size, FLinearColor(0.005f, 0.009f, 0.016f, 0.52f));
	const float VignetteRadius = static_cast<float>(Center.Size() / WheelScale) + 2.0f;
	DrawBand(LayerId + 1, 0.0f, VignetteRadius, 0.0f, 360.0f,
		FLinearColor(0.007f, 0.012f, 0.022f, 0.08f), FLinearColor(0.0f, 0.0f, 0.0f, 0.66f));
	DrawBand(LayerId + 2, 251.0f, 283.0f, 0.0f, 360.0f,
		FLinearColor(0.18f, 0.32f, 0.43f, 0.13f), FLinearColor::Transparent);
	DrawBand(LayerId + 3, 263.0f, 264.0f, 0.0f, 360.0f,
		FLinearColor(0.30f, 0.46f, 0.58f, 0.34f), FLinearColor(0.30f, 0.46f, 0.58f, 0.34f));
	DrawBand(LayerId + 3, 91.0f, 92.0f, 0.0f, 360.0f,
		FLinearColor(0.32f, 0.52f, 0.68f, 0.20f), FLinearColor(0.32f, 0.52f, 0.68f, 0.20f));

	const float TileSweep = 360.0f / Options.Num() - TileGapDegrees;
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		const float Hover = HoverAlphas[Index];
		const float Angle = SlotAngle(Index);
		const float Start = Angle - TileSweep * 0.5f;
		const float Radius = OuterRadius + 12.0f * Hover;
		const FLinearColor Accent = Options[Index].AccentColor;
		const FLinearColor InnerTint = FMath::Lerp(FLinearColor(0.026f, 0.044f, 0.064f, 0.93f),
			FLinearColor(Accent.R * 0.10f, Accent.G * 0.10f, Accent.B * 0.10f, 0.96f), Hover);
		const FLinearColor OuterTint = FMath::Lerp(FLinearColor(0.012f, 0.024f, 0.043f, 0.96f),
			FLinearColor(Accent.R * 0.21f, Accent.G * 0.21f, Accent.B * 0.21f, 0.97f), Hover);
		const FLinearColor Edge(Accent.R, Accent.G, Accent.B, 0.20f + 0.75f * Hover);
		DrawBand(LayerId + 4, InnerRadius, Radius, Start, TileSweep, InnerTint, OuterTint);
		DrawBand(LayerId + 5, InnerRadius, InnerRadius + 1.3f, Start, TileSweep,
			FLinearColor(Accent.R, Accent.G, Accent.B, 0.24f), FLinearColor::Transparent);
		DrawBand(LayerId + 5, Radius - 1.5f - Hover, Radius, Start, TileSweep, Edge, Edge);
		if (Hover > 0.01f)
		{
			DrawBand(LayerId + 4, Radius, Radius + 11.0f, Start, TileSweep,
				FLinearColor(Accent.R, Accent.G, Accent.B, 0.36f * Hover), FLinearColor::Transparent);
		}

		const FVector2D TileCenter = Center + DirectionAt(Angle) * ((167.0f + 6.0f * Hover) * WheelScale);
		if (HotkeyLabels.IsValidIndex(Index))
		{
			DrawText(LayerId + 7, TileCenter + FVector2D(0.0, -32.0 * WheelScale), HotkeyLabels[Index], LabelFont, Accent);
		}
		DrawText(LayerId + 7, TileCenter + FVector2D(0.0, -8.0 * WheelScale), Options[Index].DisplayName, NameFont, Ink);
		DrawText(LayerId + 7, TileCenter + FVector2D(0.0, 17.0 * WheelScale), Options[Index].Subtitle, CaptionFont,
			FMath::Lerp(Muted, Ink, Hover * 0.7f));
		if (Index == ActiveIndex)
		{
			const FVector2D BadgeCenter = TileCenter + FVector2D(0.0, 40.0 * WheelScale);
			const FVector2D BadgeSize = FVector2D(62.0, 18.0) * WheelScale;
			DrawBox(LayerId + 6, BadgeCenter - BadgeSize * 0.5, BadgeSize, FLinearColor(Accent.R, Accent.G, Accent.B, 0.15f));
			DrawText(LayerId + 7, BadgeCenter, LOCTEXT("Active", "● 当前"), LabelFont, Accent);
		}
	}

	DrawBand(LayerId + 5, 0.0f, HubRadius, 0.0f, 360.0f,
		FLinearColor(0.035f, 0.054f, 0.079f, 0.99f), FLinearColor(0.013f, 0.024f, 0.039f, 0.99f));
	const FLinearColor HubBorder(0.28f, 0.43f, 0.55f, 0.64f);
	DrawBand(LayerId + 6, HubRadius - 1.3f, HubRadius, 0.0f, 360.0f, HubBorder, HubBorder);
	DrawBand(LayerId + 6, HubRadius - 2.6f, HubRadius + 0.7f, PointerAngle - 19.0f, 38.0f, Highlight, Highlight);
	DrawBand(LayerId + 5, HubRadius + 0.7f, HubRadius + 7.0f, PointerAngle - 19.0f, 38.0f,
		FLinearColor(Highlight.R, Highlight.G, Highlight.B, 0.40f), FLinearColor::Transparent);
	const TArray<FVector2f> Chevron = {
		FVector2f(Center + DirectionAt(PointerAngle - 4.5f) * (81.0f * WheelScale)),
		FVector2f(Center + DirectionAt(PointerAngle) * (87.0f * WheelScale)),
		FVector2f(Center + DirectionAt(PointerAngle + 4.5f) * (81.0f * WheelScale))
	};
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 7, AllottedGeometry.ToPaintGeometry(), Chevron,
		ESlateDrawEffect::None, Fade(Highlight), true, 1.6f * WheelScale);

	DrawText(LayerId + 7, Center + FVector2D(0.0, -31.0 * WheelScale), LOCTEXT("Title", "切换角色"), CaptionFont, Muted);
	if (Options.IsValidIndex(HighlightedIndex))
	{
		DrawText(LayerId + 7, Center - FVector2D(0.0, 6.0 * WheelScale),
			Options[HighlightedIndex].DisplayName, HubFont, Highlight);
	}
	const FVector2D SlowCenter = Center + FVector2D(0.0, 26.0 * WheelScale);
	const FVector2D SlowSize = FVector2D(86.0, 20.0) * WheelScale;
	DrawBox(LayerId + 6, SlowCenter - SlowSize * 0.5, SlowSize, FLinearColor(0.18f, 0.31f, 0.42f, 0.27f));
	DrawText(LayerId + 7, SlowCenter, SlowMotionLabel, LabelFont, Ink);

	const FVector2D HintCenter = Center + FVector2D(0.0, 289.0 * WheelScale);
	const FText Hint = LOCTEXT("Hint", "移动鼠标 / 滚轮选择  ·  松开 Tab / 左键确认  ·  右键 / Esc 取消");
	const FVector2D HintSize = (FVector2D(FontMeasure->Measure(Hint, CaptionFont).X, 0.0) + FVector2D(36.0, 29.0)) * WheelScale;
	DrawBox(LayerId + 6, HintCenter - HintSize * 0.5, HintSize, FLinearColor(0.012f, 0.022f, 0.036f, 0.85f));
	DrawText(LayerId + 7, HintCenter, Hint, CaptionFont, Ink);
	return LayerId + 7;
}

#undef LOCTEXT_NAMESPACE
