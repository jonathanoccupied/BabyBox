"""Deployment addresses for the private studio. No DNS or network probes."""
from ipaddress import IPv4Address, IPv4Network
import os
import re

LAN_RANGES = tuple(IPv4Network(cidr) for cidr in ('10.0.0.0/8', '172.16.0.0/12', '192.168.0.0/16'))
LABEL = re.compile(r'[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?')


def lan_ip():
    """Match the host-side Docker binding exactly. No wildcard or public fallback."""
    value = os.environ.get('STUDIO_LAN_IP', '')
    if os.environ.get('BABYBOX_DEMO') == '1':
        if value != '127.0.0.1':
            raise ValueError('Demo requires loopback')
        return value
    try:
        address = IPv4Address(value)
    except ValueError:
        raise ValueError('STUDIO_LAN_IP must be a private IPv4 address') from None
    if str(address) != value or not any(address in subnet for subnet in LAN_RANGES):
        raise ValueError('STUDIO_LAN_IP must be a private IPv4 address')
    return value


def legacy_hosts():
    """Only the studio IP and an optional literal DNS name can identify a snapshot."""
    address = lan_ip()
    alias = os.environ.get('STUDIO_LEGACY_HOST', '').lower()
    if not alias:
        return frozenset((address,))
    labels = alias.split('.')
    if (len(alias) > 253 or labels[-1].isdigit() or
            not all(LABEL.fullmatch(label) for label in labels)):
        raise ValueError('STUDIO_LEGACY_HOST must be a DNS host name without scheme or port')
    return frozenset((address, alias))


def reserve_bytes(value):
    """Keep free space for the host and in-flight transcodes."""
    if not re.fullmatch(r"[1-9][0-9]{0,3}",value):
        raise ValueError("BABYBOX_RESERVE_GIB must be an integer from 1 to 9999")
    return int(value)*1024**3
