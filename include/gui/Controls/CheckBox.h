#pragma once

#include "gui/Controls/SelectableControl.h"

namespace gui
{
    /// 复选框：左侧方框标记 + 右侧文案，点击任意位置在选中 / 未选中之间切换。
    class CheckBox : public SelectableControl
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(SelectableControl)

    public:
        CheckBox();
        ~CheckBox() override;

        CheckBox(const CheckBox &) = delete;
        CheckBox &operator=(const CheckBox &) = delete;

    protected:
        void DrawGlyph(ID2D1DeviceContext *dc, D2D1_POINT_2F origin, float size) override;
        void Activate() override;

    private:
        /// 勾线的圆头描边样式（惰性创建，随控件存活）
        Microsoft::WRL::ComPtr<ID2D1StrokeStyle> m_checkStroke;
    };
} // namespace gui
