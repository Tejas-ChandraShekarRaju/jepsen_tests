#!/bin/bash
# Script to run Jepsen test for demo app

set -e

echo "=== Jepsen Demo Test Runner ==="

# Check if binaries exist
if [ ! -f "demo-server" ] || [ ! -f "demo-client" ]; then
    echo "Error: Binaries not found. Running make..."
    make
fi

# Check for Leiningen
if ! command -v lein &> /dev/null; then
    echo "Error: Leiningen (lein) not found!"
    echo ""
    echo "To install Leiningen:"
    echo "  wget https://raw.githubusercontent.com/technomancy/leiningen/stable/bin/lein"
    echo "  chmod +x lein"
    echo "  sudo mv lein /usr/local/bin/"
    echo "  lein self-install"
    echo ""
    echo "Or install via package manager:"
    echo "  sudo apt-get install leiningen  # Debian/Ubuntu"
    echo ""
    exit 1
fi

echo "Installing dependencies..."
lein deps

echo "Running Jepsen test..."
echo "This will:"
echo "  1. Start demo-server and demo-client processes"
echo "  2. Generate 120 concurrent read/write operations (5 processes × 3 keys × 8 ops)"
echo "  3. Record operation history with nanosecond precision timing"
echo "  4. Verify linearizability using Knossos checker with CAS Register model"
echo "  5. Analyze if operations can be reordered into valid sequential execution"
echo ""

lein run

