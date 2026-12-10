#include "pch.h"

#include "DashboardPage.xaml.h"
#if __has_include("DashboardPage.g.cpp")
#include "DashboardPage.g.cpp"
#endif

#include "PageCommon.h"

namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

using x17::controllers::PageId;

namespace winrt::X17ForceLab::implementation {

void DashboardPage::OnNavigatedTo(const Microsoft::UI::Xaml::Navigation::NavigationEventArgs& args) {
    if (const auto* services = x17::views::shellServicesFrom(args.Parameter())) {
        Attach(*services);
    }
}

void DashboardPage::Attach(const x17::views::ShellServices& services) {
    m_services = services;
    x17::views::applyHeader(m_services.controller->navigation().descriptor(PageId::Dashboard), PageTitle(), PageSubtitle());
    Render();
}

void DashboardPage::Render() {
    const auto snapshot = m_services.controller->dashboard().snapshot();
    const auto analyses = m_services.controller->sessionAnalyses();
    std::string status;
    for (const auto& analysis : analyses) {
        status += analysis.name + ": " + analysis.status + "\n";
    }
    SessionStatusText().Text(to_hstring(status.empty() ? "No session analysis has been run." : status));

    SpinParityText().Text(L"Spin-parity hypothesis: " + to_hstring(snapshot.spinParity));

    auto metrics = MetricsGrid().Children();
    metrics.Clear();
    metrics.Append(x17::views::makeMetricCard("X17 Mass", snapshot.x17Mass));
    metrics.Append(x17::views::makeMetricCard("Interaction Range", snapshot.interactionRange));
    metrics.Append(x17::views::makeMetricCard("Electron Coupling", snapshot.electronCoupling));
    metrics.Append(x17::views::makeMetricCard("Neutron Coupling", snapshot.neutronCoupling));
    metrics.Append(x17::views::makeMetricCard("Proton Coupling", snapshot.protonCoupling));
    metrics.Append(x17::views::makeMetricCard("Monte Carlo Events", snapshot.monteCarloEvents));
    metrics.Append(x17::views::makeMetricCard("Fit Status", snapshot.fitStatus));

    auto rows = HypothesisList().Children();
    rows.Clear();
    for (const auto& row : snapshot.hypotheses) {
        muxc::Grid line;
        muxc::ColumnDefinition nameColumn;
        nameColumn.Width(Microsoft::UI::Xaml::GridLengthHelper::FromValueAndType(1, Microsoft::UI::Xaml::GridUnitType::Star));
        muxc::ColumnDefinition statusColumn;
        statusColumn.Width(Microsoft::UI::Xaml::GridLengthHelper::Auto());
        line.ColumnDefinitions().Append(nameColumn);
        line.ColumnDefinitions().Append(statusColumn);

        muxc::TextBlock name;
        name.Text(to_hstring(row.hypothesis));
        name.Style(x17::views::findStyle(L"BodyStrongTextBlockStyle"));
        name.VerticalAlignment(Microsoft::UI::Xaml::VerticalAlignment::Center);
        line.Children().Append(name);

        auto badge = x17::views::makeBadge(row.status, x17::views::badgeKindForStatus(row.status));
        muxc::Grid::SetColumn(badge, 1);
        line.Children().Append(badge);

        Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(line, to_hstring(row.hypothesis + ": " + row.status));
        rows.Append(line);
    }
}

void DashboardPage::ConfigureButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.navigateTo) {
        m_services.navigateTo("x17-explorer");
    }
}

void DashboardPage::ResultsButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.navigateTo) {
        m_services.navigateTo("results");
    }
}

void DashboardPage::RunBundledAnalysesButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    const auto started = m_services.controller->statistics().startResearch({});
    if (!started && started.error() != x17::services::JobError::AlreadyRunning) {
        const auto message = x17::services::describe(started.error());
        ResearchLaunchError().Message(to_hstring(message));
        ResearchLaunchError().IsOpen(true);
        m_services.controller->logger().error("research", message);
        return;
    }
    if (started) {
        m_services.controller->logger().info("research", "Started all bundled analyses with the default research settings from Dashboard.");
    }
    ResearchLaunchError().IsOpen(false);
    m_services.navigateTo("statistical-analysis");
}

void DashboardPage::ResearchButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.navigateTo) m_services.navigateTo("statistical-analysis");
}

void DashboardPage::PlanDiscoveryButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.navigateTo) m_services.navigateTo("experiment-designer");
}

void DashboardPage::DataButton_Click(const IInspectable&, const Microsoft::UI::Xaml::RoutedEventArgs&) {
    if (m_services.navigateTo) m_services.navigateTo("data-explorer");
}
} // namespace winrt::X17ForceLab::implementation
