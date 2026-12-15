#pragma once

#include <gui/Core/Control.h>
#include <gui/Rendering/D2D.h>

#include <functional>
#include <string>

namespace hadal
{
    constexpr gui::Color Ink(unsigned rgb, unsigned alpha = 255)
    {
        return { static_cast<uint8_t>(alpha), static_cast<uint8_t>(rgb >> 16),
            static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb) };
    }

    inline constexpr auto Background = Ink(0x090F15);
    inline constexpr auto PanelColor = Ink(0x101B23);
    inline constexpr auto LineColor = Ink(0x233742);
    inline constexpr auto TextColor = Ink(0xEDF6F6);
    inline constexpr auto Muted = Ink(0x9BADB7);
    inline constexpr auto Cyan = Ink(0x71F3D2);
    inline constexpr auto Amber = Ink(0xF5BD76);
    inline constexpr auto Blue = Ink(0x8CADFF);

    struct Echo
    {
        int id;
        const wchar_t* name;
        int bearing;
        int meters;
        int intensity;
        gui::Color color;
    };

    Echo Contact(int index);
    std::wstring Code(int index);

    class Canvas : public gui::Control
    {
    public:
        int DrawCount() const noexcept { return m_drawCount; }
        int SizeChanges() const noexcept { return m_sizeChanges; }

    protected:
        void RenderOverride() final;
        void OnContentSizeChanged(gui::Size) final { ++m_sizeChanges; }
        void OnDetached() override { m_surface = nullptr; }
        virtual void Paint(ID2D1DeviceContext& dc, gui::Size size) = 0;

    private:
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        int m_drawCount = 0;
        int m_sizeChanges = 0;
    };

    class Mark final : public Canvas
    {
        void Paint(ID2D1DeviceContext& dc, gui::Size size) override;
    };

    class Sparkline final : public Canvas
    {
    public:
        Sparkline(gui::Color color, int series) : m_color(color), m_series(series) {}

    private:
        void Paint(ID2D1DeviceContext& dc, gui::Size size) override;
        gui::Color m_color;
        int m_series;
    };

    class Atlas final : public Canvas
    {
    public:
        void Range(int kilometers);

    private:
        void Paint(ID2D1DeviceContext& dc, gui::Size size) override;
        int m_range = 2;
    };

    class Sweep final : public Canvas
    {
    public:
        explicit Sweep(std::function<void(int)> select) : m_select(std::move(select)) {}
        void Update(float time, float pingAge, int selected, int range);
        HCURSOR CursorOverride(gui::Point pointInRoot) const override;

    private:
        int ContactAt(gui::Point local) const;
        void OnPointerMoved(gui::PointerArgs& args) override;
        void OnPointerReleased(gui::PointerArgs& args) override;
        void Paint(ID2D1DeviceContext& dc, gui::Size size) override;

        std::function<void(int)> m_select;
        float m_time = 1.8f;
        float m_pingAge = 2.0f;
        int m_selected = 0;
        int m_range = 2;
        int m_hover = -1;
    };

    class Waveform final : public Canvas
    {
    public:
        void Update(float time, float pingAge);

    private:
        void OnPointerMoved(gui::PointerArgs& args) override;
        void Paint(ID2D1DeviceContext& dc, gui::Size size) override;

        float m_time = 0.0f;
        float m_pingAge = 2.0f;
        float m_cursor = -1.0f;
    };
}
