#!/bin/bash
# Install the T501 tablet driver system-wide (Ubuntu/Debian).
set -e
cd "$(dirname "$0")"

if [ "$(id -u)" -ne 0 ]; then
    echo "run with sudo: sudo ./install.sh"
    exit 1
fi

make t501d t501-capture
install -m 755 t501d /usr/local/bin/t501d
install -m 755 t501-capture /usr/local/bin/t501-capture
install -m 755 t501-test /usr/local/bin/t501-test 2>/dev/null || true

mkdir -p /etc/t501 /usr/share/doc/t501
[ -f /etc/t501/t501.ini ] || install -m 644 t501.ini /etc/t501/t501.ini
install -m 644 README.md /usr/share/doc/t501/README.md
install -m 644 etc/t501d.service /etc/systemd/system/t501d.service
install -m 644 etc/90-t501.rules /etc/udev/rules.d/90-t501.rules

systemctl daemon-reload
udevadm control --reload
systemctl enable t501d.service

if [ -f /etc/t501/t501.ini ]; then
    systemctl restart t501d.service || true
fi

echo
echo "installed. status:  systemctl status t501d"
echo "config:             /etc/t501/t501.ini"
echo "capture traffic:    sudo t501-capture -c /etc/t501/t501.ini -o capture.csv"
