#pragma once

#include "gui/Core/Types.h"
#include <yoga/Yoga.h>

namespace gui::detail
{
	constexpr YGOverflow ToYogaOverflow(Overflow value) noexcept
	{
		switch (value)
		{
		case Overflow::Hidden: return YGOverflowHidden;
		case Overflow::Scroll: return YGOverflowScroll;
		case Overflow::Visible:
		default:                return YGOverflowVisible;
		}
	}

	constexpr YGFlexDirection ToYogaFlexDirection(FlexDirection value) noexcept
	{
		switch (value)
		{
		case FlexDirection::Row:           return YGFlexDirectionRow;
		case FlexDirection::RowReverse:    return YGFlexDirectionRowReverse;
		case FlexDirection::ColumnReverse: return YGFlexDirectionColumnReverse;
		case FlexDirection::Column:
		default:                           return YGFlexDirectionColumn;
		}
	}

	constexpr YGWrap ToYogaWrap(FlexWrap value) noexcept
	{
		switch (value)
		{
		case FlexWrap::Wrap:        return YGWrapWrap;
		case FlexWrap::WrapReverse: return YGWrapWrapReverse;
		case FlexWrap::NoWrap:
		default:                    return YGWrapNoWrap;
		}
	}

	constexpr YGJustify ToYogaJustify(FlexJustify value) noexcept
	{
		switch (value)
		{
		case FlexJustify::End:          return YGJustifyFlexEnd;
		case FlexJustify::Center:       return YGJustifyCenter;
		case FlexJustify::SpaceBetween: return YGJustifySpaceBetween;
		case FlexJustify::SpaceAround:  return YGJustifySpaceAround;
		case FlexJustify::SpaceEvenly:  return YGJustifySpaceEvenly;
		case FlexJustify::Start:
		default:                        return YGJustifyFlexStart;
		}
	}

	constexpr YGAlign ToYogaAlign(FlexAlign value) noexcept
	{
		switch (value)
		{
		case FlexAlign::Start:        return YGAlignFlexStart;
		case FlexAlign::End:          return YGAlignFlexEnd;
		case FlexAlign::Center:       return YGAlignCenter;
		case FlexAlign::Stretch:      return YGAlignStretch;
		case FlexAlign::Baseline:     return YGAlignBaseline;
		case FlexAlign::SpaceBetween: return YGAlignSpaceBetween;
		case FlexAlign::SpaceAround:  return YGAlignSpaceAround;
		case FlexAlign::SpaceEvenly:  return YGAlignSpaceEvenly;
		case FlexAlign::Auto:
		default:                           return YGAlignAuto;
		}
	}
} // namespace gui::detail
