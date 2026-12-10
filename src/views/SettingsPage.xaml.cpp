#include "pch.h"

#include "SettingsPage.xaml.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif

#include "PageCommon.h"
#include "persistence/LocalSettings.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <thread>
#include <psapi.h>

using x17::models::ThemePreference;

namespace winrt::X17ForceLab::implementation {

void SettingsPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

namespace {

// Order of the RadioButtons items declared in SettingsPage.xaml.
constexpr std::array kThemeOrder{ThemePreference::System, ThemePreference::Light, ThemePreference::Dark};

// Names of the LogLevelFilter items declared in SettingsPage.xaml, in x17::core::kLogLevels order.
constexpr std::array<std::string_view, 6> kLogLevelNames{"Trace", "Debug", "Info", "Warning", "Error", "Critical"};
constexpr std::size_t kDefaultLogLevelIndex = 2;
// Rebuilding thousands of rows on every refresh would stall the UI; Copy still exports every entry.
constexpr std::size_t kMaxDisplayedLogEntries = 500;

[[nodiscard]] x17::views::BadgeKind logBadge(x17::core::LogLevel level) noexcept {
    switch (level) {
    case x17::core::LogLevel::Warning: return x17::views::BadgeKind::Uncertainty;
    case x17::core::LogLevel::Error:
    case x17::core::LogLevel::Critical: return x17::views::BadgeKind::Exclusion;
    default: return x17::views::BadgeKind::Neutral;
    }
}

} // namespace

void SettingsPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    RefreshCompute();
    x17::views::applyHeader(m_services.controller->navigation().descriptor(x17::controllers::PageId::Settings), PageTitle(), PageSubtitle());

    const auto current = m_services.controller->settings().theme();
    const auto it = std::ranges::find(kThemeOrder, current);
    m_loading = true;
    ThemeSelector().SelectedIndex(static_cast<int32_t>(it - kThemeOrder.begin()));
    m_loading = false;

    if (!m_validationTimer) {
        if (const auto dispatcher = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread()) {
            m_validationTimer = dispatcher.CreateTimer();
            m_validationTimer.Interval(std::chrono::milliseconds{100});
            m_validationTimer.Tick([weak = get_weak()](const auto&, const auto&) {
                if (const auto self = weak.get()) {
                    self->RefreshValidation();
                }
            });
        }
    }
    m_displayedValidation.reset();
    RefreshValidation();

    if (!m_logTimer) {
        if (const auto dispatcher = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread()) {
            m_logTimer = dispatcher.CreateTimer();
            m_logTimer.Interval(std::chrono::milliseconds{500});
            m_logTimer.Tick([weak = get_weak()](const auto&, const auto&) {
                if (const auto self = weak.get()) {
                    self->RefreshLog(false);
                }
            });
        }
    }
    m_displayedLogLevel.reset();
    if (ShowConsoleToggle().IsOn()) {
        RefreshLog(true);
        if (m_logTimer) {
            m_logTimer.Start();
        }
    }
}

void SettingsPage::RefreshComputeButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    RefreshCompute();
}

void SettingsPage::RefreshCompute() {
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) {
        ComputeInfoText().Text(L"CPU backend; GPU backend unavailable. Process-memory query failed.");
        m_services.controller->logger().warning("compute", std::format("Process-memory query failed: Win32 {}", GetLastError()));
        return;
    }
    const auto threads = std::thread::hardware_concurrency();
    const auto simulation = m_services.controller->simulation().snapshot();
    const auto events = simulation.result ? simulation.result->events.size() : 0;
    ComputeInfoText().Text(to_hstring(std::format(
        "Backend: CPU (C++ worker threads). GPU backend: unavailable, not implemented.\n"
        "Hardware concurrency: {}. Process working set: {:.2f} MiB; peak working set: {:.2f} MiB.\n"
        "Retained simulation events: {}; estimated event storage {:.2f} MiB. Resource snapshot, not a benchmark.",
        threads ? std::to_string(threads) : "not reported",
        static_cast<double>(memory.WorkingSetSize) / (1024.0 * 1024.0),
        static_cast<double>(memory.PeakWorkingSetSize) / (1024.0 * 1024.0), events,
        static_cast<double>(x17::simulation::MonteCarloEngine::estimatedEventMemoryBytes(events)) / (1024.0 * 1024.0))));
}

void SettingsPage::OnNavigatedFrom(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs&) {
    if (m_validationTimer) {
        m_validationTimer.Stop();
    }
    if (m_logTimer) {
        m_logTimer.Stop();
    }
}

void SettingsPage::ShowConsoleToggle_Toggled(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    const bool shown = ShowConsoleToggle().IsOn();
    ConsolePanel().Visibility(shown ? Microsoft::UI::Xaml::Visibility::Visible : Microsoft::UI::Xaml::Visibility::Collapsed);
    if (shown) {
        RefreshLog(true);
        if (m_logTimer) {
            m_logTimer.Start();
        }
    } else {
        if (m_logTimer) {
            m_logTimer.Stop();
        }
        LogEntriesList().Children().Clear();
        LogCopyStatusText().Text(L"");
        m_displayedLogLevel.reset();
    }
}

void SettingsPage::LogLevelFilter_SelectionChanged(const IInspectable&, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs&) {
    // Also raised while the XAML is loaded (SelectedIndex), before Attach provides the controller.
    if (m_services.controller == nullptr || !ShowConsoleToggle().IsOn()) {
        return;
    }
    LogCopyStatusText().Text(L"");
    RefreshLog(true);
}

x17::core::LogLevel SettingsPage::SelectedLogLevel() {
    const auto index = LogLevelFilter().SelectedIndex();
    const auto position = index >= 0 && static_cast<std::size_t>(index) < x17::core::kLogLevels.size()
        ? static_cast<std::size_t>(index) : kDefaultLogLevelIndex;
    return x17::core::kLogLevels[position];
}

void SettingsPage::RefreshLog(bool force) {
    if (m_services.controller == nullptr) {
        return;
    }
    const auto& logger = m_services.controller->logger();
    const auto level = SelectedLogLevel();
    const auto sequence = logger.lastSequence();
    const auto retained = logger.size();
    if (!force && m_displayedLogLevel == level && m_displayedLogSequence == sequence && m_displayedLogSize == retained) {
        return;
    }
    m_displayedLogLevel = level;
    m_displayedLogSequence = sequence;
    m_displayedLogSize = retained;

    const auto entries = logger.entries(level);
    const auto shown = std::min(entries.size(), kMaxDisplayedLogEntries);
    auto summary = std::format(
        "{} {} at {} or above, newest first. {} of the {} entries recorded this session are retained "
        "(capacity {}; {} overwritten).",
        entries.size(), entries.size() == 1 ? "entry" : "entries",
        kLogLevelNames[static_cast<std::size_t>(level)], retained, sequence, logger.capacity(),
        logger.discardedCount());
    if (shown < entries.size()) {
        summary += std::format(" Showing the {} most recent; Copy exports all {}.", shown, entries.size());
    }
    if (const auto dropped = logger.droppedCount(); dropped > 0) {
        summary += std::format(" {} entries could not be recorded (out of memory).", dropped);
    }
    LogCountText().Text(to_hstring(summary));

    auto rows = LogEntriesList().Children();
    rows.Clear();
    const Microsoft::UI::Xaml::Media::FontFamily monospace{L"Cascadia Mono, Consolas"};
    for (auto it = entries.rbegin(); it != entries.rbegin() + static_cast<std::ptrdiff_t>(shown); ++it) {
        Microsoft::UI::Xaml::Controls::Grid row;
        row.ColumnSpacing(8);
        Microsoft::UI::Xaml::Controls::ColumnDefinition badgeColumn;
        badgeColumn.Width(Microsoft::UI::Xaml::GridLengthHelper::FromPixels(88));
        row.ColumnDefinitions().Append(badgeColumn);
        row.ColumnDefinitions().Append(Microsoft::UI::Xaml::Controls::ColumnDefinition{});

        auto badge = x17::views::makeBadge(x17::core::toString(it->level), logBadge(it->level));
        badge.VerticalAlignment(Microsoft::UI::Xaml::VerticalAlignment::Top);
        badge.HorizontalAlignment(Microsoft::UI::Xaml::HorizontalAlignment::Left);
        row.Children().Append(badge);

        Microsoft::UI::Xaml::Controls::TextBlock line;
        line.FontFamily(monospace);
        line.TextWrapping(Microsoft::UI::Xaml::TextWrapping::Wrap);
        line.IsTextSelectionEnabled(true);
        line.Text(to_hstring(std::format("{}  {}: {}", x17::core::formatLogTimestamp(it->time), it->category, it->message)));
        Microsoft::UI::Xaml::Controls::Grid::SetColumn(line, 1);
        row.Children().Append(line);
        rows.Append(row);
    }
}

void SettingsPage::CopyLogButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.controller == nullptr) {
        return;
    }
    const auto level = SelectedLogLevel();
    const auto entries = m_services.controller->logger().entries(level);
    const auto& build = m_services.controller->buildInfo();
    std::wstring text = to_hstring(std::format("X17 Force Lab {} ({}, {}) diagnostic log; minimum level {}; {} entries, oldest first",
        build.softwareVersion, build.configuration, build.architecture,
        kLogLevelNames[static_cast<std::size_t>(level)], entries.size())).c_str();
    text += L"\r\n";
    for (const auto& entry : entries) {
        text += to_hstring(x17::core::formatLogEntry(entry));
        text += L"\r\n";
    }
    try {
        Windows::ApplicationModel::DataTransfer::DataPackage package;
        package.SetText(text);
        Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
        Windows::ApplicationModel::DataTransfer::Clipboard::Flush();
        LogCopyStatusText().Text(to_hstring(std::format("Copied {} {} to the clipboard.",
            entries.size(), entries.size() == 1 ? "entry" : "entries")));
    } catch (const winrt::hresult_error& error) {
        LogCopyStatusText().Text(L"The clipboard is unavailable: " + error.message());
        m_services.controller->logger().warning("settings", "Diagnostic log not copied: clipboard unavailable");
    }
}

void SettingsPage::ClearLogButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.controller == nullptr) {
        return;
    }
    m_services.controller->logger().clear();
    LogCopyStatusText().Text(L"");
    RefreshLog(true);
}

void SettingsPage::RunValidationButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (!m_validationTimer) {
        ValidationErrorInfoBar().Message(L"The UI dispatcher is unavailable; validation not started.");
        ValidationErrorInfoBar().IsOpen(true);
        return;
    }
    const auto threads = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, 64);
    const auto started = m_services.controller->validation().startValidationSuite(threads);
    if (!started) {
        ValidationErrorInfoBar().Message(to_hstring(x17::services::describe(started.error())));
        ValidationErrorInfoBar().IsOpen(true);
        return;
    }
    m_displayedValidation.reset();
    ValidationErrorInfoBar().IsOpen(false);
    ValidationResultsList().Children().Clear();
    RefreshValidation();
}

void SettingsPage::CancelValidationButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    m_services.controller->validation().cancelValidationSuite();
    RefreshValidation();
}

void SettingsPage::RefreshValidation() {
    if (m_services.controller == nullptr) {
        return;
    }
    const auto snapshot = m_services.controller->validation().validationSnapshot();
    const bool running = snapshot.status == x17::services::JobStatus::Running;
    RunValidationButton().IsEnabled(!running);
    CancelValidationButton().IsEnabled(running && !snapshot.cancellationRequested);
    ValidationProgress().Value(snapshot.requested > 0
        ? 100.0 * static_cast<double>(snapshot.completed) / static_cast<double>(snapshot.requested) : 0.0);
    if (m_validationTimer) {
        if (running) {
            m_validationTimer.Start();
        } else {
            m_validationTimer.Stop();
        }
    }
    if (running) {
        ValidationSummaryText().Text(to_hstring(std::format("{} validation suite: {} of {} validations completed",
            snapshot.cancellationRequested ? "Cancelling" : "Running", snapshot.completed, snapshot.requested)));
        return;
    }
    if (snapshot.status == x17::services::JobStatus::Idle) {
        return;
    }
    if (snapshot.status == x17::services::JobStatus::Cancelled || snapshot.status == x17::services::JobStatus::Failed) {
        ValidationSummaryText().Text(snapshot.status == x17::services::JobStatus::Cancelled
            ? L"Validation suite cancelled; no result is reported." : L"Validation suite failed; no result is reported.");
        ValidationResultsList().Children().Clear();
        m_displayedValidation.reset();
        if (snapshot.error) {
            ValidationErrorInfoBar().Message(to_hstring(x17::diagnostics::describe(*snapshot.error)));
            ValidationErrorInfoBar().IsOpen(true);
        } else if (snapshot.workerError) {
            ValidationErrorInfoBar().Message(to_hstring(x17::services::describe(*snapshot.workerError)));
            ValidationErrorInfoBar().IsOpen(true);
        }
        return;
    }
    if (!snapshot.result || snapshot.result == m_displayedValidation) {
        return;
    }
    m_displayedValidation = snapshot.result;
    const auto& results = *snapshot.result;
    const auto count = [&results](x17::diagnostics::ValidationStatus status) {
        return std::ranges::count(results, status, &x17::diagnostics::ValidationResult::status);
    };
    ValidationSummaryText().Text(to_hstring(std::format("Completed: {} PASS, {} WARNING, {} FAIL",
        count(x17::diagnostics::ValidationStatus::Pass), count(x17::diagnostics::ValidationStatus::Warning),
        count(x17::diagnostics::ValidationStatus::Fail))));

    auto rows = ValidationResultsList().Children();
    rows.Clear();
    for (const auto& result : results) {
        const auto text = x17::controllers::formatValidationResult(result);
        const auto kind = result.status == x17::diagnostics::ValidationStatus::Pass ? x17::views::BadgeKind::Compatible
            : result.status == x17::diagnostics::ValidationStatus::Warning           ? x17::views::BadgeKind::Uncertainty
                                                                                     : x17::views::BadgeKind::Exclusion;
        Microsoft::UI::Xaml::Controls::Grid row;
        row.ColumnSpacing(12);
        Microsoft::UI::Xaml::Controls::ColumnDefinition badgeColumn;
        badgeColumn.Width(Microsoft::UI::Xaml::GridLengthHelper::FromPixels(90));
        row.ColumnDefinitions().Append(badgeColumn);
        row.ColumnDefinitions().Append(Microsoft::UI::Xaml::Controls::ColumnDefinition{});

        auto badge = x17::views::makeBadge(text.status, kind);
        badge.VerticalAlignment(Microsoft::UI::Xaml::VerticalAlignment::Top);
        badge.HorizontalAlignment(Microsoft::UI::Xaml::HorizontalAlignment::Left);
        row.Children().Append(badge);

        Microsoft::UI::Xaml::Controls::StackPanel lines;
        lines.Spacing(2);
        Microsoft::UI::Xaml::Controls::TextBlock name;
        name.Style(x17::views::findStyle(L"BodyStrongTextBlockStyle"));
        name.Text(to_hstring(text.name));
        Microsoft::UI::Xaml::Controls::TextBlock measurement;
        measurement.TextWrapping(Microsoft::UI::Xaml::TextWrapping::Wrap);
        measurement.IsTextSelectionEnabled(true);
        measurement.Text(to_hstring(text.measurement));
        Microsoft::UI::Xaml::Controls::TextBlock details;
        details.Style(x17::views::findStyle(L"X17MetricNoteStyle"));
        details.TextWrapping(Microsoft::UI::Xaml::TextWrapping::Wrap);
        details.IsTextSelectionEnabled(true);
        details.Text(to_hstring(text.details));
        lines.Children().Append(name);
        lines.Children().Append(measurement);
        lines.Children().Append(details);
        Microsoft::UI::Xaml::Controls::Grid::SetColumn(lines, 1);
        row.Children().Append(lines);
        rows.Append(row);
    }
}

void SettingsPage::ThemeSelector_SelectionChanged(const IInspectable&, const Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs&) {
    if (m_loading || m_services.controller == nullptr) {
        return;
    }
    const auto index = ThemeSelector().SelectedIndex();
    if (index < 0 || index >= static_cast<int32_t>(kThemeOrder.size())) {
        return;
    }
    const auto theme = kThemeOrder[static_cast<std::size_t>(index)];
    // WinUI may raise SelectionChanged for the programmatic selection made in Attach after m_loading
    // is reset; an unchanged theme is neither re-saved nor logged unless a previous save failed.
    if (theme == m_services.controller->settings().theme() && !ThemePersistenceInfoBar().IsOpen()) {
        return;
    }
    m_services.controller->settings().setTheme(theme);
    if (m_services.applyTheme) {
        m_services.applyTheme(theme);
    }
    const auto saved = x17::persistence::saveThemePreference(theme);
    if (saved) {
        ThemePersistenceInfoBar().IsOpen(false);
        m_services.controller->logger().info("settings", std::format("Theme set to {} and saved",
            theme == ThemePreference::System ? "system setting" : theme == ThemePreference::Light ? "light" : "dark"));
    } else {
        m_services.controller->logger().warning("settings", "Theme preference not saved: " + saved.error());
        ThemePersistenceInfoBar().Title(L"Settings not saved");
        ThemePersistenceInfoBar().Message(to_hstring(saved.error()));
        ThemePersistenceInfoBar().IsOpen(true);
    }
}

} // namespace winrt::X17ForceLab::implementation
