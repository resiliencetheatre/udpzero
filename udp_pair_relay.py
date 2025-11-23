#!/usr/bin/env python3
import argparse
import socket
import subprocess
import sys

def install_nft_rules(vps_ip, listen_port, peerA, peerB):
    (peerA_ip, peerA_port) = peerA
    (peerB_ip, peerB_port) = peerB

    # Delete old table if present (quietly)
    subprocess.run(
        ["nft", "delete", "table", "ip", "relay_dynamic"],
        check=False,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )

    nft_script = f"""
table ip relay_dynamic {{
    chain prerouting {{
        type nat hook prerouting priority dstnat;

        # A -> B
        ip saddr {peerA_ip} udp sport {peerA_port} udp dport {listen_port} dnat to {peerB_ip}:{peerB_port}

        # B -> A
        ip saddr {peerB_ip} udp sport {peerB_port} udp dport {listen_port} dnat to {peerA_ip}:{peerA_port}
    }}

    chain postrouting {{
        type nat hook postrouting priority srcnat;

        # SNAT: both peers always see VPS_IP:listen_port as the other endpoint
        ip daddr {{ {peerA_ip}, {peerB_ip} }} ip protocol udp snat to {vps_ip}:{listen_port}
    }}
}}
"""

    subprocess.run(
        ["nft", "-f", "-"],
        input=nft_script.encode("utf-8"),
        check=True,
    )


def main():
    parser = argparse.ArgumentParser(
        description="Learn two UDP peers (by IP:port) and install nftables relay rules."
    )
    parser.add_argument("--vps-ip", required=True, help="Public IP of this VPS")
    parser.add_argument("--listen-port", type=int, default=40000,
                        help="UDP port on VPS to listen on (default: 40000)")
    args = parser.parse_args()

    vps_ip = args.vps_ip
    listen_port = args.listen_port

    # Bind UDP socket
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", listen_port))
    print(f"[+] Listening on UDP 0.0.0.0:{listen_port} to learn two peers...")
    print("[+] Peers must both send to this port; they may be behind the same CGNAT.")

    peerA = None  # (ip, port)
    peerB = None  # (ip, port)

    try:
        while True:
            data, addr = sock.recvfrom(2048)
            src_ip, src_port = addr
            print(f"[+] Received {len(data)} bytes from {src_ip}:{src_port}")

            if peerA is None:
                peerA = (src_ip, src_port)
                print(f"[+] Learned peer A: {peerA_ip_repr(peerA)}")
                continue

            if peerB is None and (src_ip, src_port) != peerA:
                peerB = (src_ip, src_port)
                print(f"[+] Learned peer B: {peerB_ip_repr(peerB)}")
                break

            # Ignore other packets until both peers known
    finally:
        sock.close()

    print(f"[+] Installing nftables relay: {peerA_ip_repr(peerA)} <-> {peerB_ip_repr(peerB)}")
    try:
        install_nft_rules(vps_ip, listen_port, peerA, peerB)
    except subprocess.CalledProcessError as e:
        print(f"[!] Failed to install nftables rules: {e}", file=sys.stderr)
        sys.exit(1)

    print("[+] nftables relay installed successfully.")
    print("[+] Inspect with:  sudo nft list table ip relay_dynamic")

def peerA_ip_repr(peer):
    ip, port = peer
    return f"{ip}:{port}"

# Reuse same function name for B, readability only
peerB_ip_repr = peerA_ip_repr

if __name__ == "__main__":
    main()
