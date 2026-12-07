#pragma once

#include <algorithm>
#include <array>
#include <iostream>
#include "Renderer.h"
#include "Dependencies/GLFW/glfw-3.4/include/GLFW/glfw3.h"

class TitleScreen
{
public:
    enum class Action { None, NewGame, Continue, Exit, Sound, Effects };

    TitleScreen(Renderer& renderer, const std::wstring& installed, const std::wstring& source)
        : m_Renderer(renderer)
    {
        for (size_t i = 0; i < Layers().size(); ++i)
        {
            const auto& layer = Layers()[i];
            m_Textures[i] = m_Renderer.LoadImage(installed + layer.file);
            if (!m_Textures[i] && !source.empty())
            {
                m_Textures[i] = m_Renderer.LoadImage(source + layer.file);
            }
            if (!m_Textures[i])
            {
                std::wcerr << L"[Title] Image unavailable: " << layer.file << L'\n';
            }
        }
    }

    ~TitleScreen()
    {
        glDeleteTextures((GLsizei)m_Textures.size(), m_Textures.data());
    }

    TitleScreen(const TitleScreen&) = delete;
    TitleScreen& operator=(const TitleScreen&) = delete;

    bool SettingsOpen() const { return m_Settings; }
    int RequestedVolume() const { return m_RequestedVolume; }
    void Release() { m_Dragging = false; }
    void Back()
    {
        m_Settings = false;
        Release();
        m_Focus = Control::Slider;
    }

    Action Click(int width, int height, int x, int y, int volume)
    {
        const Layout layout(width, height);
        if (m_Settings)
        {
            m_Focus = HitControl(layout, x, y);
            m_Dragging = m_Focus == Control::Slider;
            switch (m_Focus)
            {
            case Control::Slider: return Drag(width, height, x);
            case Control::Number: SelectNumber(volume); break;
            case Control::Effects: return Action::Effects;
            case Control::Return: Back(); break;
            default: break;
            }
            return Action::None;
        }
        const int row = Hit(layout, x, y);
        switch (row)
        {
        case 0: return Action::NewGame;
        case 1: return Action::Continue;
        case 2: m_Settings = true; return Action::None;
        case 3: return Action::Exit;
        default: return Action::None;
        }
    }

    Action Drag(int width, int height, int x)
    {
        const Layout layout(width, height);
        if (!m_Dragging || layout.scale <= 0) return Action::None;
        return Volume(static_cast<int>((x - layout.X(SliderStart)) * 100.f /
                                       (layout.scale * SliderLength) + .5f));
    }

    Action Key(int key, int volume, bool shift = false)
    {
        if (!m_Settings) return Action::None;
        if (key == GLFW_KEY_ESCAPE) { Back(); return Action::None; }
        if (key == GLFW_KEY_TAB)
        {
            const int current = static_cast<int>(m_Focus);
            m_Focus = static_cast<Control>(current < 0 ? (shift ? 3 : 0) : (current + (shift ? 3 : 1)) % 4);
            if (m_Focus == Control::Number) SelectNumber(volume);
            return Action::None;
        }
        const bool enter = key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER;
        if (m_Focus == Control::Slider)
        {
            if (key == GLFW_KEY_LEFT || key == GLFW_KEY_DOWN) return Volume(volume - 1);
            if (key == GLFW_KEY_RIGHT || key == GLFW_KEY_UP) return Volume(volume + 1);
            if (key == GLFW_KEY_HOME) return Volume(0);
            if (key == GLFW_KEY_END) return Volume(100);
        }
        if (m_Focus == Control::Number)
        {
            if (enter)
            {
                m_Focus = Control::Slider;
                return Action::None;
            }
            if (key == GLFW_KEY_BACKSPACE || key == GLFW_KEY_DELETE)
            {
                if (m_SelectAll || key == GLFW_KEY_DELETE) m_Number.clear();
                else if (!m_Number.empty()) m_Number.pop_back();
            }
            else
            {
                int digit = key - GLFW_KEY_0;
                if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9) digit = key - GLFW_KEY_KP_0;
                if (digit < 0 || digit > 9) return Action::None;
                if (m_SelectAll || m_Number == L"0") m_Number.clear();
                if (m_Number.size() >= 3) return Action::None;
                m_Number += static_cast<wchar_t>(L'0' + digit);
            }
            m_SelectAll = false;
            if (m_Number.empty()) return Action::None;
            const Action action = Volume(std::stoi(m_Number));
            m_Number = std::to_wstring(m_RequestedVolume);
            return action;
        }
        if (enter || key == GLFW_KEY_SPACE)
        {
            if (m_Focus == Control::Effects) return Action::Effects;
            if (m_Focus == Control::Return) Back();
        }
        return Action::None;
    }

    void Draw(int width, int height, int x, int y, int volume, bool effects)
    {
        const Layout layout(width, height);
        DrawLayer(layout, 0);
        DrawLayer(layout, 1);
        DrawLayer(layout, 2);
        if (m_Settings)
        {
            DrawSettings(layout, HitControl(layout, x, y), volume, effects);
            return;
        }
        const int hover = Hit(layout, x, y);
        for (int row = 0; row < 4; ++row)
        {
            DrawLayer(layout, FirstMenu + row, hover == row ? 1.09f : 1.f);
        }
        if (hover >= 0)
        {
            const auto& bar = Layers()[Selection].bounds;
            const float barY = Layers()[FirstMenu + hover].bounds.y + 2.f;
            if (m_Textures[Selection])
            {
                m_Renderer.Image(m_Textures[Selection], layout.X(bar.x), layout.Y(barY),
                                 bar.width * layout.scale, bar.height * layout.scale);
            }
            else
            {
                m_Renderer.Rect(layout.X(bar.x), layout.Y(barY), bar.width * layout.scale,
                                bar.height * layout.scale, Color(.32f, .76f, .92f));
            }
        }
    }

private:
    enum { CanvasWidth = 1672, CanvasHeight = 941, FirstMenu = 3, Selection = 7, LayerCount = 8 };

    struct Rect { float x, y, width, height; };
    struct Layer { const wchar_t* file; Rect bounds; const wchar_t* fallback; int textSize; };

    struct Layout
    {
        float scale, left, top;
        Layout(int width, int height)
            : scale(std::min(width / (float)CanvasWidth, height / (float)CanvasHeight)),
              left((width - CanvasWidth * scale) * .5f),
              top((height - CanvasHeight * scale) * .5f)
        {
        }
        float X(float x) const { return left + x * scale; }
        float Y(float y) const { return top + y * scale; }
    };

    enum class Control { None = -1, Slider, Number, Effects, Return };
    static constexpr float SliderStart = 143.f, SliderLength = 384.f;

    static Rect Bounds(Control control)
    {
        switch (control)
        {
        case Control::Slider: return {125, 528, 420, 68};
        case Control::Number: return {563, 530, 120, 62};
        case Control::Effects: return {545, 634, 138, 58};
        case Control::Return: return {124, 730, 174, 62};
        default: return {};
        }
    }

    static Control HitControl(const Layout& l, int x, int y)
    {
        for (auto control : {Control::Slider, Control::Number, Control::Effects, Control::Return})
        {
            const Rect r = Bounds(control);
            if (x >= l.X(r.x) && x < l.X(r.x + r.width) && y >= l.Y(r.y) && y < l.Y(r.y + r.height))
                return control;
        }
        return Control::None;
    }

    Action Volume(int value)
    {
        m_RequestedVolume = std::max(0, std::min(100, value));
        return Action::Sound;
    }

    void SelectNumber(int volume)
    {
        m_Number = std::to_wstring(volume);
        m_SelectAll = true;
    }

    void DrawSettings(const Layout& l, Control hover, int volume, bool effects)
    {
        const Color navy(.055f, .091f, .14f), border(.26f, .34f, .40f), cyan(.42f, .82f, .94f);
        const Color ivory(.99f, .95f, .84f), muted(.72f, .77f, .78f);
        auto rect = [&](float x, float y, float w, float h, Color c) {
            m_Renderer.Rect(l.X(x), l.Y(y), w * l.scale, h * l.scale, c);
        };
        auto circle = [&](float x, float y, float r, Color c) {
            m_Renderer.Ellipse(l.X(x), l.Y(y), r * l.scale, r * l.scale, c, c);
        };
        auto capsule = [&](Rect r, Color c) {
            const float radius = r.height * .5f;
            rect(r.x + radius, r.y, r.width - r.height, r.height, c);
            circle(r.x + radius, r.y + radius, radius, c);
            circle(r.x + r.width - radius, r.y + radius, radius, c);
        };
        auto text = [&](float x, float y, const std::wstring& value, int size, Color c) {
            m_Renderer.Text(l.X(x), l.Y(y), value, c, std::max(1, int(size * l.scale + .5f)));
        };
        auto active = [&](Control c) { return hover == c || m_Focus == c; };

        rect(92, 388, 636, 435, border);
        rect(94, 390, 632, 431, navy);
        rect(94, 420, 5, 45, cyan);
        text(134, 407, L"설정", 43, ivory);
        text(134, 490, L"사운드", 30, ivory);
        const float knob = SliderStart + SliderLength * volume / 100.f;
        capsule({SliderStart - 5, 556, SliderLength + 10, 10}, border);
        rect(SliderStart, 556, knob - SliderStart, 10, cyan);
        circle(SliderStart, 561, 5, cyan);
        circle(knob, 561, 16, active(Control::Slider) ? cyan : border);
        circle(knob, 561, 11, ivory);

        const Rect number = Bounds(Control::Number);
        rect(number.x, number.y, number.width, number.height, active(Control::Number) ? cyan : border);
        rect(number.x + 2, number.y + 2, number.width - 4, number.height - 4, navy);
        const bool editing = m_Focus == Control::Number;
        const std::wstring value = editing ? m_Number : std::to_wstring(volume);
        if (editing && m_SelectAll) rect(574, 540, 60, 40, Color(.16f, .37f, .49f));
        text(578, 541, value, 30, ivory);
        if (editing && !m_SelectAll) rect(579.f + value.size() * 18.f, 546, 2, 30, cyan);
        text(644, 547, L"%", 21, muted);

        rect(134, 611, 549, 1, border);
        text(134, 642, L"화면 효과", 30, ivory);
        const Rect toggle = Bounds(Control::Effects);
        capsule(toggle, active(Control::Effects) ? cyan : border);
        capsule({toggle.x + 2, toggle.y + 2, toggle.width - 4, toggle.height - 4},
                effects ? Color(.13f, .38f, .48f) : Color(.12f, .16f, .20f));
        circle(effects ? toggle.x + toggle.width - 29 : toggle.x + 29, toggle.y + 29, 21, ivory);
        text(effects ? toggle.x + 21 : toggle.x + 60, toggle.y + 15, effects ? L"ON" : L"OFF", 23, ivory);
        rect(134, 714, 549, 1, border);
        text(134, 741, L"돌아가기", 30, active(Control::Return) ? cyan : ivory);
    }

    static const std::array<Layer, LayerCount>& Layers()
    {
        // Positions are from DawnVillage/layout.svg.
        static const std::array<Layer, LayerCount> layers = {{
            {L"background.png", {0, 0, CanvasWidth, CanvasHeight}, L"", 0},
            {L"title.png", {91, 182, 590, 120}, L"잔향의 시대", 105},
            {L"intro.png", {102, 322, 770, 30}, L"당신이 죽을 때마다, 당신의 흔적을 이어받은 누군가가 태어난다", 27},
            {L"menu_start.png", {138, 418, 179, 47}, L"시작하기", 43},
            {L"menu_continue.png", {140, 501, 177, 48}, L"이어하기", 43},
            {L"menu_settings.png", {139, 582, 87, 47}, L"설정", 43},
            {L"menu_exit.png", {138, 665, 93, 44}, L"종료", 43},
            {L"selection.png", {105, 420, 8, 45}, L"", 0}
        }};
        return layers;
    }

    int Hit(const Layout& layout, int x, int y) const
    {
        for (int row = 0; row < 4; ++row)
        {
            const auto& bounds = Layers()[FirstMenu + row].bounds;
            const float left = Layers()[Selection].bounds.x - 10.f;
            const float right = bounds.x + bounds.width * 1.09f + 18.f;
            if (x >= layout.X(left) && x < layout.X(right) &&
                y >= layout.Y(bounds.y - 10.f) && y < layout.Y(bounds.y + bounds.height + 10.f))
            {
                return row;
            }
        }
        return -1;
    }

    void DrawLayer(const Layout& layout, size_t i, float emphasis = 1.f)
    {
        const auto& layer = Layers()[i];
        const auto& bounds = layer.bounds;
        const float y = bounds.y - bounds.height * (emphasis - 1.f) * .5f;
        if (m_Textures[i])
        {
            m_Renderer.Image(m_Textures[i], layout.X(bounds.x), layout.Y(y),
                             bounds.width * layout.scale * emphasis, bounds.height * layout.scale * emphasis);
        }
        else if (layer.textSize)
        {
            DrawLabel(layout, bounds.x, y, layer.fallback, layer.textSize * emphasis);
        }
    }

    void DrawLabel(const Layout& layout, float x, float y, const std::wstring& label, float size)
    {
        m_Renderer.Text(layout.X(x), layout.Y(y), label, Color(1.f, .94f, .81f),
                        std::max(1, (int)(size * layout.scale + .5f)));
    }

    Renderer& m_Renderer;
    std::array<GLuint, LayerCount> m_Textures{};
    bool m_Settings = false;
    Control m_Focus = Control::Slider;
    bool m_Dragging = false, m_SelectAll = false;
    int m_RequestedVolume = 0;
    std::wstring m_Number;
};
