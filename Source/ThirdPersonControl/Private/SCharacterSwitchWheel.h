#pragma once

#include "CharacterSwitchSubsystem.h"
#include "Widgets/SCompoundWidget.h"

class SCharacterSwitchWheel final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCharacterSwitchWheel)
		: _ActiveIndex(INDEX_NONE)
		, _HighlightedIndex(0)
		, _TimeDilation(0.1f)
	{}
		SLATE_ARGUMENT(TArray<FCharacterSwitchOption>, Options)
		SLATE_ARGUMENT(int32, ActiveIndex)
		SLATE_ARGUMENT(int32, HighlightedIndex)
		SLATE_ARGUMENT(float, TimeDilation)
		SLATE_ARGUMENT(TFunction<void(int32)>, OnHighlightChanged)
		SLATE_ARGUMENT(TFunction<void(int32)>, OnConfirmSelection)
		SLATE_ARGUMENT(TFunction<void()>, OnCancel)
		SLATE_ARGUMENT(TFunction<void()>, OnSwitchKeyReleased)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void TickUnscaled(float RealDeltaTime);
	void SetActiveIndex(int32 Index);
	void SetHighlightedIndex(int32 Index);
	void SetTapToggleMode(bool bEnabled);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override;
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override;

private:
	float SlotAngle(int32 Index) const;
	void Highlight(int32 Index);
	void Cycle(int32 Direction);
	FReply Confirm();
	FReply Cancel();

	TArray<FCharacterSwitchOption> Options;
	TArray<float> HoverAlphas;
	TArray<FText> HotkeyLabels;
	FText SlowMotionLabel;
	TFunction<void(int32)> OnHighlightChanged;
	TFunction<void(int32)> OnConfirmSelection;
	TFunction<void()> OnCancel;
	TFunction<void()> OnSwitchKeyReleased;
	int32 ActiveIndex = INDEX_NONE;
	int32 HighlightedIndex = 0;
	float OpenElapsed = 0.0f;
	float OpenAlpha = 0.0f;
	float PointerAngle = 0.0f;
	bool bTapToggleMode = true;
};
