#include "physics/X17Model.h"

#include <cmath>

namespace x17::physics {

std::expected<core::Energy, PhysicsError> BosonModel::electronPairPartialWidth() const noexcept {
    if (!parameters_.electronCoupling) {
        return std::unexpected(PhysicsError::InvalidParameter);
    }
    return electronPairWidth(spinParity(), parameters_.mass, *parameters_.electronCoupling);
}

std::unique_ptr<ForceMediator> BosonModel::toMediator() const {
    const MediatorParameters mediator{
        parameters_.mass, parameters_.width, parameters_.electronCoupling,
        parameters_.protonCoupling, parameters_.neutronCoupling};
    switch (spinParity()) {
    case BosonSpinParity::Vector: return std::make_unique<VectorMediator>(mediator);
    case BosonSpinParity::AxialVector: return std::make_unique<AxialVectorMediator>(mediator);
    case BosonSpinParity::Scalar: return std::make_unique<ScalarMediator>(mediator);
    case BosonSpinParity::Pseudoscalar: return std::make_unique<PseudoscalarMediator>(mediator);
    }
    return nullptr;
}

std::expected<std::unique_ptr<X17Model>, PhysicsError> X17Model::create(
    BosonSpinParity spinParity, BosonParameters parameters) {
    const auto finiteCoupling = [](const std::optional<core::Coupling>& coupling) {
        return !coupling || coupling->isFinite();
    };
    if (!parameters.mass.isFinite() || !finiteCoupling(parameters.electronCoupling) ||
        !finiteCoupling(parameters.protonCoupling) || !finiteCoupling(parameters.neutronCoupling) ||
        (parameters.width && !parameters.width->isFinite()) ||
        (parameters.branchingRatio && !std::isfinite(*parameters.branchingRatio))) {
        return std::unexpected(PhysicsError::NonFiniteInput);
    }
    if (parameters.mass.value() <= 0.0) {
        return std::unexpected(PhysicsError::NonPositiveMass);
    }
    if ((parameters.width && parameters.width->value() < 0.0) ||
        (parameters.branchingRatio && (*parameters.branchingRatio < 0.0 || *parameters.branchingRatio > 1.0))) {
        return std::unexpected(PhysicsError::InvalidParameter);
    }
    switch (spinParity) {
    case BosonSpinParity::Vector: return std::make_unique<VectorX17>(parameters);
    case BosonSpinParity::AxialVector: return std::make_unique<AxialVectorX17>(parameters);
    case BosonSpinParity::Scalar: return std::make_unique<ScalarX17>(parameters);
    case BosonSpinParity::Pseudoscalar: return std::make_unique<PseudoScalarX17>(parameters);
    }
    return std::unexpected(PhysicsError::InvalidParameter);
}

} // namespace x17::physics
