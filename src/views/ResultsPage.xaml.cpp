#include "pch.h"

#include "ResultsPage.xaml.h"
#if __has_include("ResultsPage.g.cpp")
#include "ResultsPage.g.cpp"
#endif

#include "PageCommon.h"

#include <array>
#include <chrono>
#include <ctime>
#include <format>
#include <iomanip>
#include <sstream>
#include <string>

#include <shobjidl_core.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.FileProperties.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>

namespace mux = winrt::Microsoft::UI::Xaml;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;
namespace storage = winrt::Windows::Storage;
namespace pickers = winrt::Windows::Storage::Pickers;

namespace winrt::X17ForceLab::implementation {

namespace {

[[nodiscard]] std::string utcNow() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
    gmtime_s(&utc, &now);
    std::ostringstream stream;
    stream << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return stream.str();
}

[[nodiscard]] std::string themeName(x17::models::ThemePreference theme) {
    switch (theme) {
    case x17::models::ThemePreference::System: return "System";
    case x17::models::ThemePreference::Light: return "Light";
    case x17::models::ThemePreference::Dark: return "Dark";
    }
    return "Unknown";
}

} // namespace

void ResultsPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void ResultsPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    const auto& page = m_services.controller->navigation().descriptor(x17::controllers::PageId::Results);
    x17::views::applyHeader(page, PageTitle(), PageSubtitle());
    RefreshReport();
}

void ResultsPage::ShowError(std::wstring_view title, const winrt::hstring& message) {
    ReportStatusInfoBar().Severity(muxc::InfoBarSeverity::Error);
    ReportStatusInfoBar().Title(hstring{title});
    ReportStatusInfoBar().Message(message);
    ReportStatusInfoBar().IsOpen(true);
    if (m_services.controller != nullptr) {
        m_services.controller->logger().error("project", winrt::to_string(title) + ": " + winrt::to_string(message));
    }
}

void ResultsPage::RefreshReport() {
    const auto document = m_services.controller->projectDocument();
    const auto& hypothesis = document.hypothesis;
    const auto simulation = document.lastSimulation;

    std::string dataSources = document.datasetReferences.empty()
        ? "No external dataset references."
        : "References (not automatically loaded): ";
    for (std::size_t i = 0; i < document.datasetReferences.size(); ++i) {
        if (i > 0) dataSources += "; ";
        dataSources += document.datasetReferences[i];
    }
    const std::string simulationConfiguration = simulation
        ? std::format("{} | {} of {} events | seed {} | parent mass {:.8g} MeV/c^2",
            simulation->status, simulation->completedEvents, simulation->requestedEvents,
            simulation->randomSeed, simulation->parentMassMeV)
        : "Not run.";
    const std::string reproducibility = simulation
        ? std::format("Software {} | theme {} | {} | requested {} | completed {} | seed {} | event payload {}",
            m_services.controller->buildInfo().softwareVersion, themeName(document.theme), simulation->status,
            simulation->requestedEvents, simulation->completedEvents, simulation->randomSeed,
            simulation->resultPayloadAvailable ? "available in this session" : "not included")
        : std::format("Software {} | theme {} | no simulation metadata",
            m_services.controller->buildInfo().softwareVersion, themeName(document.theme));
    const std::string parameters = std::format(
        "Mass {:.8g} MeV/c^2 ({}) | width {} MeV | electron coupling {} | proton coupling {} | neutron coupling {}",
        hypothesis.mass.value.value(), x17::core::label(hypothesis.mass.provenance),
        hypothesis.width ? std::format("{:.8g}", hypothesis.width->value.value()) : "Not configured",
        hypothesis.electronCoupling
            ? std::format("{:.8g}", hypothesis.electronCoupling->value.value()) : "Not configured",
        hypothesis.protonCoupling
            ? std::format("{:.8g}", hypothesis.protonCoupling->value.value()) : "Not configured",
        hypothesis.neutronCoupling
            ? std::format("{:.8g}", hypothesis.neutronCoupling->value.value()) : "Not configured");

    const auto analyses = m_services.controller->sessionAnalyses();
    std::vector<std::pair<std::string, std::string>> sections{
        {"Model tested", std::format("X17 {} — HYPOTHETICAL", x17::models::displayName(hypothesis.spinParity))},
        {"Parameters", parameters},
        {"Data sources", dataSources},
        {"Simulation configuration", simulationConfiguration},
        {"Workspace-wide fit quality", "Not run."},
        {"Uncertainties", "Not available; no uncertainty propagation has been run."},
        {"Systematics", "Not modeled."},
        {"Significance", "Not calculated."},
        {"Constraints", "No experimental constraints loaded."},
        {"Warnings", "Workspace fields above exclude the independent session analyses below. "
                     "Each analysis retains its original inputs; it is not evidence that X17 exists."},
        {"Reproducibility information", reproducibility}};
    for (const auto& analysis : analyses) {
        sections.emplace_back(analysis.name, analysis.status + " | " + analysis.provenance + "\n" + analysis.details);
    }

    auto grid = ReportGrid();
    grid.Children().Clear();
    grid.RowDefinitions().Clear();
    int32_t row = 0;
    for (const auto& [nameText, valueText] : sections) {
        grid.RowDefinitions().Append(muxc::RowDefinition{});
        muxc::TextBlock name;
        name.Text(to_hstring(nameText));
        name.Style(x17::views::findStyle(L"BodyStrongTextBlockStyle"));
        muxc::Grid::SetRow(name, row);
        grid.Children().Append(name);
        muxc::TextBlock value;
        value.Text(to_hstring(valueText));
        value.Style(x17::views::findStyle(L"X17PageSubtitleStyle"));
        value.TextWrapping(mux::TextWrapping::Wrap);
        muxc::Grid::SetRow(value, row);
        muxc::Grid::SetColumn(value, 1);
        grid.Children().Append(value);
        ++row;
    }

    ExportManifestButton().IsEnabled(simulation.has_value());
    const auto run = m_services.controller->simulation().snapshot();
    ExportFigureButton().IsEnabled(run.result && !run.result->events.empty());
    ReportProvenanceText().Text(L"Report metadata reflects the current workspace. Missing analyses remain explicitly not run/not available. "
        L"Project imports do not load external datasets or restore event payloads; a historical run status is metadata only.");
}

void ResultsPage::RefreshReportButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    RefreshReport();
}

void ResultsPage::CopySummaryButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    try {
        winrt::Windows::ApplicationModel::DataTransfer::DataPackage package;
        package.SetText(to_hstring(m_services.controller->summaryText()));
        winrt::Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
        winrt::Windows::ApplicationModel::DataTransfer::Clipboard::Flush();
        ReportStatusInfoBar().Severity(muxc::InfoBarSeverity::Success);
        ReportStatusInfoBar().Title(L"Summary copied");
        ReportStatusInfoBar().Message(L"The current summary and available session analyses were copied to the clipboard.");
        ReportStatusInfoBar().IsOpen(true);
    } catch (const winrt::hresult_error& error) {
        ShowError(L"Copy failed", error.message());
    }
}

void ResultsPage::ExportFigureButton_Click(const IInspectable&, const mux::RoutedEventArgs&) {
    const auto svg = m_services.controller->simulationFigureSvg();
    if (!svg) {
        ShowError(L"Figure unavailable", to_hstring(x17::visualization::describe(svg.error())));
        return;
    }
    PickAndWriteAsync("x17-simulation-mass", ".svg", *svg, "Truth-level simulation mass figure exported.");
}

winrt::fire_and_forget ResultsPage::PickAndWriteAsync(
    std::string suggestedName, std::string extension, std::string content, std::string successMessage) {
    const auto weak = get_weak();
    try {
        if (m_services.nativeWindowHandle == 0) {
            ShowError(L"Export unavailable", L"The application window handle is not available.");
            co_return;
        }
        pickers::FileSavePicker picker;
        picker.SuggestedStartLocation(pickers::PickerLocationId::DocumentsLibrary);
        picker.FileTypeChoices().Insert(to_hstring(extension + " file"),
            winrt::single_threaded_vector<hstring>({to_hstring(extension)}));
        picker.SuggestedFileName(to_hstring(suggestedName));
        picker.as<::IInitializeWithWindow>()->Initialize(
            reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSaveFileAsync();
        if (!file) co_return;
        co_await storage::FileIO::WriteTextAsync(file, to_hstring(content));
        if (const auto self = weak.get()) {
            self->m_services.controller->logger().info(
                "project", successMessage + " File: " + winrt::to_string(file.Name()));
            self->ReportStatusInfoBar().Severity(muxc::InfoBarSeverity::Success);
            self->ReportStatusInfoBar().Title(L"Export complete");
            self->ReportStatusInfoBar().Message(to_hstring(successMessage));
            self->ReportStatusInfoBar().IsOpen(true);
        }
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) {
            self->ShowError(L"Export failed", error.message().c_str());
        }
    }
}

winrt::fire_and_forget ResultsPage::SaveProjectButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const auto json = x17::persistence::ProjectFile::serialize(
        m_services.controller->projectDocument());
    if (!json) {
        ShowError(L"Project save failed", to_hstring(x17::persistence::describe(json.error())));
        co_return;
    }
    PickAndWriteAsync("x17-project", ".x17project", *json, "Project configuration saved.");
    co_return;
}

winrt::fire_and_forget ResultsPage::LoadProjectButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const auto weak = get_weak();
    try {
        if (m_services.nativeWindowHandle == 0) {
            ShowError(L"Project load unavailable", L"The application window handle is not available.");
            co_return;
        }
        pickers::FileOpenPicker picker;
        picker.SuggestedStartLocation(pickers::PickerLocationId::DocumentsLibrary);
        picker.FileTypeFilter().Append(L".x17project");
        picker.as<::IInitializeWithWindow>()->Initialize(
            reinterpret_cast<HWND>(m_services.nativeWindowHandle));
        const auto file = co_await picker.PickSingleFileAsync();
        if (!file) co_return;
        const auto properties = co_await file.GetBasicPropertiesAsync();
        if (properties.Size() > x17::persistence::ProjectFile::MaximumFileBytes) {
            ShowError(L"Project load failed", to_hstring(x17::persistence::describe(
                x17::persistence::ProjectFileError::FileTooLarge)));
            co_return;
        }
        const auto text = co_await storage::FileIO::ReadTextAsync(file);
        const auto parsed = x17::persistence::ProjectFile::parse(winrt::to_string(text));
        if (!parsed) {
            ShowError(L"Project load failed", to_hstring(x17::persistence::describe(parsed.error())));
            co_return;
        }
        const auto restored = m_services.controller->restoreProject(*parsed);
        if (!restored) {
            ShowError(L"Project load failed", to_hstring(x17::persistence::describe(restored.error())));
            co_return;
        }
        if (m_services.applyTheme) m_services.applyTheme(parsed->theme);
        RefreshReport();
        ReportStatusInfoBar().Severity(muxc::InfoBarSeverity::Informational);
        ReportStatusInfoBar().Title(L"Project opened");
        ReportStatusInfoBar().Message(L"Configuration restored. External dataset references and simulation event payloads were not loaded.");
        ReportStatusInfoBar().IsOpen(true);
    } catch (const winrt::hresult_error& error) {
        if (const auto self = weak.get()) {
            self->ShowError(L"Project load failed", error.message().c_str());
        }
    }
}

winrt::fire_and_forget ResultsPage::ExportManifestButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    const auto document = m_services.controller->projectDocument();
    const auto manifest = x17::persistence::ProjectFile::simulationManifestJson(
        document, m_services.controller->buildInfo(), utcNow());
    if (!manifest) {
        ShowError(L"Manifest export failed", to_hstring(x17::persistence::describe(manifest.error())));
        co_return;
    }
    PickAndWriteAsync("x17-simulation-manifest", ".json", *manifest,
        "Simulation manifest exported with the run's actual status and event counts.");
    co_return;
}

winrt::fire_and_forget ResultsPage::ExportJsonButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    PickAndWriteAsync("x17-scientific-report", ".json",
        x17::persistence::ProjectFile::reportJson(m_services.controller->projectDocument(), m_services.controller->sessionAnalyses()),
        "Scientific report JSON exported. Unavailable analyses remain marked as such.");
    co_return;
}

winrt::fire_and_forget ResultsPage::ExportCsvButton_Click(
    const IInspectable&, const mux::RoutedEventArgs&) {
    PickAndWriteAsync("x17-scientific-report", ".csv",
        x17::persistence::ProjectFile::reportCsv(m_services.controller->projectDocument(), m_services.controller->sessionAnalyses()),
        "Scientific report CSV exported with units and provenance columns.");
    co_return;
}

} // namespace winrt::X17ForceLab::implementation
