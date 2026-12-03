#pragma once

#include "gui/Controls/SelectableControl.h"

#include <string>

namespace gui
{
    /// 单选框：同组内互斥。
    /// 组的划分 = 同一父容器下 GroupName 相同的单选框（空名字也算一个组）。
    class RadioButton : public SelectableControl
    {
    public:
        RadioButton();
        ~RadioButton() override;

        RadioButton(const RadioButton &) = delete;
        RadioButton &operator=(const RadioButton &) = delete;

        // 覆盖了带参版本，需要把基类的无参 getter 一并引入，避免名字被隐藏
        using SelectableControl::IsChecked;

        /// 置为选中时自动取消同组其它单选框
        void IsChecked(bool value) override;

        void GroupName(const std::wstring &value) { m_groupName = value; }
        const std::wstring &GroupName() const noexcept { return m_groupName; }

    protected:
        void DrawGlyph(ID2D1DeviceContext *dc, D2D1_POINT_2F origin, float size) override;
        void Activate() override;

    private:
        /// 取消同一父容器下、同组其它单选框的选中状态
        void UncheckSiblingsInGroup();

        std::wstring m_groupName;
    };
} // namespace gui
