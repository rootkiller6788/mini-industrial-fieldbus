#!/usr/bin/env python3
"""
demo_topology.py — Fieldbus Topology Visualization Demo

Demonstrates network topology analysis for industrial fieldbus systems.
Computes worst-case latency for various topologies and visualizes
the gateway routing table.

L3: Graph theory applied to fieldbus topologies
L4: Token ring latency, Shannon capacity, Little's Law queue dimensioning

Reference: IEC 61158, IEC 61784
"""

def token_ring_latency(token_hold_us, num_stations, msg_time_us):
    """Compute worst-case PROFIBUS DP token ring latency.
    Formula: T_wc = T_token * (N-1) + T_msg + T_token"""
    return token_hold_us * (num_stations - 1) + msg_time_us + token_hold_us

def bus_topology_latency(cable_length_m, num_nodes, baud_rate, bits_per_frame):
    """Compute bus topology latency (e.g., CAN, RS-485).
    Includes propagation delay + transmission delay."""
    vf = 0.67  # velocity factor for copper
    c = 3e8
    prop_delay = cable_length_m / (vf * c)
    tx_delay = bits_per_frame / baud_rate
    return (prop_delay + tx_delay) * 1e6  # microseconds

def star_topology_latency(cable_length_m, baud_rate, bits_per_frame):
    """Compute star topology latency (switched Ethernet).
    Each node has dedicated link; latency = single link delay."""
    return bus_topology_latency(cable_length_m, 1, baud_rate, bits_per_frame)

def mm1_queue(arrival_rate, service_rate):
    """M/M/1 queue metrics."""
    rho = arrival_rate / service_rate
    if rho >= 1.0:
        return {'stable': False}
    L = rho / (1.0 - rho)
    W = 1.0 / (service_rate - arrival_rate)
    return {'stable': True, 'rho': rho, 'L': L, 'W': W, 'W_ms': W * 1000}

def md1_queue(arrival_rate, service_rate):
    """M/D/1 queue metrics (Pollaczek-Khinchine)."""
    rho = arrival_rate / service_rate
    if rho >= 1.0:
        return {'stable': False}
    L = rho + (rho * rho) / (2.0 * (1.0 - rho))
    W = (2.0 - rho) / (2.0 * service_rate * (1.0 - rho))
    return {'stable': True, 'rho': rho, 'L': L, 'W': W, 'W_ms': W * 1000}

def shannon_capacity(bandwidth, snr_db):
    """Shannon-Hartley channel capacity."""
    snr_linear = 10.0 ** (snr_db / 10.0)
    return bandwidth * __import__('math').log2(1.0 + snr_linear)

def main():
    print("=" * 70)
    print("  mini-fieldbus-gateway — Topology & Queueing Demo")
    print("=" * 70)

    # Topology comparison
    topologies = [
        ("CAN Bus (40m, 1Mbps)", 40.0, 30, 1e6, 108),
        ("PROFIBUS DP (200m, 1.5Mbps)", 200.0, 32, 1.5e6, 255 * 11),
        ("EtherCAT Ring (100m, 100Mbps)", 100.0, 64, 100e6, 1536 * 8),
        ("Modbus RTU (1000m, 9600bps)", 1000.0, 32, 9600, 256 * 11),
    ]

    print("\n--- Topology Latency Analysis ---")
    print(f"{'Topology':<35} {'Latency(us)':>12}")
    print("-" * 47)
    for name, length, nodes, baud, bits in topologies:
        latency = bus_topology_latency(length, nodes, baud, bits)
        print(f"{name:<35} {latency:>12.1f}")

    # Token ring worst-case
    print("\n--- PROFIBUS Token Ring Worst-Case ---")
    for n in [8, 16, 32, 64]:
        wc = token_ring_latency(100, n, 200)
        print(f"  N={n:3d} stations: T_wc = {wc:.1f} us = {wc/1000:.2f} ms")

    # Queueing comparison
    print("\n--- Queueing Theory: M/M/1 vs M/D/1 ---")
    print(f"{'Lambda':>8} {'Mu':>8} {'rho':>8} {'L(M/M/1)':>10} {'W(M/M/1)':>10} {'L(M/D/1)':>10} {'W(M/D/1)':>10}")
    print("-" * 70)
    for lam, mu in [(50, 100), (80, 100), (90, 100), (95, 100)]:
        m1 = mm1_queue(lam, mu)
        d1 = md1_queue(lam, mu)
        if m1['stable'] and d1['stable']:
            print(f"{lam:>8.0f} {mu:>8.0f} {m1['rho']:>8.3f} "
                  f"{m1['L']:>10.3f} {m1['W_ms']:>10.3f} "
                  f"{d1['L']:>10.3f} {d1['W_ms']:>10.3f}")

    # Shannon capacity
    print("\n--- Shannon-Hartley Channel Capacity ---")
    for bw, snr in [(9600, 30), (500e3, 30), (1.5e6, 35), (100e6, 40)]:
        cap = shannon_capacity(bw, snr)
        print(f"  B={bw/1e3:>8.1f} kHz, SNR={snr}dB: C={cap/1e6:.2f} Mbps "
              f"(efficiency: {cap/bw*100:.1f}%)")

    # Route table visualization
    print("\n--- Example Gateway Routing Table ---")
    routes = [
        ("Modbus RTU", "Modbus TCP", 1, 10, 101),
        ("CAN 2.0A",   "EtherCAT",  0, 255, 0),
        ("PROFIBUS DP", "PROFINET",  1, 125, 1),
    ]
    print(f"{'Route':>3s} {'Source':<15s} {'Dest':<15s} {'Addr Range':<14s} {'Base':>5s}")
    print("-" * 58)
    for i, (src, dst, start, end, base) in enumerate(routes):
        print(f"{i:>3d} {src:<15s} {dst:<15s} {start:>3d}-{end:<3d}        {base:>5d}")

    print("\n" + "=" * 70)
    print("  Demo complete — All L3/L4 concepts demonstrated")
    print("=" * 70)

if __name__ == "__main__":
    main()
