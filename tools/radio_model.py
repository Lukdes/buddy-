#!/usr/bin/env python3
"""Illustrative RF physics and synthetic time-of-flight; never device ranging.

The SX127x application timestamps/ACK times are not propagation measurements.
Water outputs are plane-wave phase velocity and absorption for user-specified
constant material properties, not packet group delay or an underwater link budget.
"""
import argparse
import json
import math

C = 299_792_458.0
MU0 = 4 * math.pi * 1e-7  # Sufficient approximation for this illustrative model.
EPSILON0 = 1 / (MU0 * C * C)


def finite(value, label, positive=False):
    if not math.isfinite(value) or value < 0 or (positive and value == 0):
        raise ValueError(label + " must be finite and " + ("positive" if positive else "nonnegative"))
    return value


def synthetic_air_distance(tof_ns, *, timestamp_kind):
    """Only accepts known synthetic one-way propagation delay on a shared clock.

    Deliberately reject ESP uptime, RxDone and ACK latency rather than producing
    plausible-looking metres from timestamps the radio cannot supply accurately.
    """
    if timestamp_kind != "synthetic_shared_clock_one_way_tof":
        raise ValueError("Measured distance unavailable: SX127x software/ACK timestamps are not RF time-of-flight")
    return C * finite(tof_ns, "one-way time of flight") * 1e-9


def timing_budget(distance_m, resolution_ns=1_000_000):
    distance_m = finite(distance_m, "distance")
    resolution_ns = finite(resolution_ns, "timestamp resolution", positive=True)
    tof_ns = distance_m / C * 1e9
    return dict(synthetic=True, medium="ideal_air_approximated_as_vacuum",
                distance_ground_truth_m=distance_m, one_way_tof_ns=tof_ns,
                round_trip_propagation_ns=2 * tof_ns,
                synthetic_reconstructed_m=synthetic_air_distance(
                    tof_ns, timestamp_kind="synthetic_shared_clock_one_way_tof"),
                timestamp_resolution_ns=resolution_ns,
                one_way_distance_per_clock_tick_m=C * resolution_ns * 1e-9,
                round_trip_distance_per_clock_tick_m=C * resolution_ns * 1e-9 / 2,
                hardware_measured_distance_m=None,
                reason="Unsynchronized millisecond uptime and ACK processing/airtime/retries cannot resolve this flight time")


def lossy_medium(frequency_hz, relative_permittivity, effective_conductivity_s_m):
    """Homogeneous, isotropic, nonmagnetic medium with supplied effective loss.

    gamma = alpha + j beta = sqrt(j omega mu (sigma + j omega epsilon)).
    Conductivity must include the dielectric loss appropriate to this frequency;
    supplying DC conductivity alone can underestimate high-frequency water loss.
    omega/beta is phase velocity, not the speed of a packet envelope.
    """
    f = finite(frequency_hz, "frequency", positive=True)
    eps = EPSILON0 * finite(relative_permittivity, "relative permittivity", positive=True)
    sigma = finite(effective_conductivity_s_m, "effective conductivity")
    omega = 2 * math.pi * f
    q = sigma / (omega * eps)
    root = math.hypot(1, q)
    scale = omega * math.sqrt(MU0 * eps / 2)
    # Stable when q is near zero, unlike sqrt(sqrt(1 + q*q) - 1).
    alpha = scale * q / math.sqrt(root + 1)
    beta = scale * math.sqrt(root + 1)
    return dict(illustrative=True, frequency_hz=f,
                relative_permittivity=relative_permittivity,
                effective_conductivity_s_m=sigma,
                phase_velocity_m_s=omega / beta,
                absorption_db_per_m=20 / math.log(10) * alpha,
                field_1_over_e_depth_m=1 / alpha if alpha else None,
                packet_group_velocity_m_s=None, achievable_radio_range_m=None,
                limitations="Constant-property plane-wave model; excludes antenna detuning, interfaces, spreading and dispersion")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--distance", type=float, default=10, help="synthetic air distance in metres")
    parser.add_argument("--resolution-ns", type=float, default=1e6)
    args = parser.parse_args()
    try:
        result = dict(air=timing_budget(args.distance, args.resolution_ns),
                      illustrative_water=[lossy_medium(433e6, 81, sigma) for sigma in (0, .01, 4)],
                      water_note="The 81 / 0, 0.01, 4 S/m inputs are illustrative scenarios, not measured or frequency-calibrated glove-water properties")
    except ValueError as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
