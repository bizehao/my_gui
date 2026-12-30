#pragma once

#include "gui/Controls/SelectableControl.h"

#include <string>

namespace gui
{
    /// 单选框：同组内互斥。
    /// 组的划分 = 同一父容器下 GroupName 相同的单选框（空名字也算一个组）。
    class RadioButton : public SelectableControl
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(SelectableControl)

    public:
        RadioButton();
        ~RadioButton() override;

        RadioButton(const RadioButton &) = delete;
        RadioButton &operator=(const RadioButton &) = delete;

        static const DependencyProperty& GroupNameProperty();
        /// 组名是单选按钮的依赖属性。
        void GroupName(std::wstring value) { SetValue(GroupNameProperty(), value); }
        std::wstring GroupName() const { return GetValue<std::wstring>(GroupNameProperty()); }

    protected:
        void DrawGlyph(ID2D1DeviceContext *dc, D2D1_POINT_2F origin, float size) override;
        void Activate() override;

    private:
        /// 取消同一父容器下、同组其它单选框的选中状态
        void UncheckSiblingsInGroup();

    };
} // namespace gui
