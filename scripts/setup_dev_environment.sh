#!/bin/bash

# LEDWall Pro Mixer - Development Environment Setup Script
# Sets up development environment for Ubuntu 22.04 LTS

set -e

echo "=========================================="
echo "LEDWall Pro Mixer - Dev Environment Setup"
echo "=========================================="

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Function to print colored output
print_status() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# Check if running on Ubuntu
if [[ ! -f /etc/lsb-release ]] || ! grep -q "Ubuntu" /etc/lsb-release; then
    print_error "This script is designed for Ubuntu. Please adapt for your distribution."
    exit 1
fi

# Update system
print_status "Updating system packages..."
sudo apt update && sudo apt upgrade -y

# Install basic development tools
print_status "Installing basic development tools..."
sudo apt install -y \
    build-essential \
    cmake \
    ninja-build \
    git \
    curl \
    wget \
    pkg-config \
    clang-format \
    clang-tidy \
    gdb \
    valgrind

# Install Qt6 development packages
print_status "Installing Qt6 development packages..."
sudo apt install -y \
    qt6-base-dev \
    qt6-base-dev-tools \
    qt6-multimedia-dev \
    qt6-declarative-dev \
    qt6-tools-dev \
    qt6-tools-dev-tools \
    qml6-module-qtquick \
    qml6-module-qtquick-controls2

# Install FFmpeg development libraries
print_status "Installing FFmpeg development libraries..."
sudo apt install -y \
    libavcodec-dev \
    libavformat-dev \
    libavutil-dev \
    libswscale-dev \
    libavfilter-dev \
    libavdevice-dev

# Install OpenGL development libraries
print_status "Installing OpenGL development libraries..."
sudo apt install -y \
    libgl1-mesa-dev \
    libglu1-mesa-dev \
    libglew-dev \
    libglfw3-dev

# Install audio development libraries
print_status "Installing audio development libraries..."
sudo apt install -y \
    libasound2-dev \
    libpulse-dev \
    libjack-jackd2-dev

# Check for NVIDIA GPU and install CUDA
if lspci | grep -i nvidia > /dev/null; then
    print_status "NVIDIA GPU detected. Installing CUDA Toolkit..."
    
    # Add NVIDIA package repository
    wget https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2204/x86_64/cuda-keyring_1.0-1_all.deb
    sudo dpkg -i cuda-keyring_1.0-1_all.deb
    sudo apt update
    
    # Install CUDA Toolkit
    sudo apt install -y cuda-toolkit-12-3
    
    # Add CUDA to PATH
    echo 'export PATH=/usr/local/cuda/bin:$PATH' >> ~/.bashrc
    echo 'export LD_LIBRARY_PATH=/usr/local/cuda/lib64:$LD_LIBRARY_PATH' >> ~/.bashrc
    
    print_status "CUDA Toolkit installed. Please reboot and run 'nvidia-smi' to verify."
else
    print_warning "No NVIDIA GPU detected. CUDA features will not be available."
fi

# Install TensorRT (if CUDA is available)
if command -v nvcc >/dev/null 2>&1; then
    print_status "Installing TensorRT..."
    sudo apt install -y tensorrt
else
    print_warning "CUDA not found. Skipping TensorRT installation."
fi

# Install Python development tools (for scripts and AI model conversion)
print_status "Installing Python development tools..."
sudo apt install -y \
    python3-dev \
    python3-pip \
    python3-venv

# Install useful Python packages
pip3 install --user \
    onnx \
    onnxruntime-gpu \
    torch \
    torchvision \
    opencv-python \
    numpy \
    matplotlib

# Create project directories
print_status "Creating project directories..."
mkdir -p ~/LEDWallProMixer/{models,samples,logs,cache}

# Download sample AI models (if available)
print_status "Setting up AI models directory..."
mkdir -p ~/LEDWallProMixer/models
cd ~/LEDWallProMixer/models

# Placeholder for AI models download
# wget https://github.com/xinntao/Real-ESRGAN/releases/download/v0.1.0/RealESRGAN_x4plus.pth
print_warning "AI models need to be downloaded manually. Check docs/AI_MODELS.md for instructions."

# Install VSCode extensions (if code command is available)
if command -v code >/dev/null 2>&1; then
    print_status "Installing recommended VSCode extensions..."
    code --install-extension ms-vscode.cpptools
    code --install-extension ms-vscode.cmake-tools
    code --install-extension ms-vscode.cpptools-extension-pack
    code --install-extension nvidia.nsight-vscode-edition
    code --install-extension slevesque.shader
    code --install-extension raczzalan.webgl-glsl-editor
else
    print_warning "VSCode not found. Install VSCode and run extensions manually."
fi

# Set up git hooks (if in git repository)
if [[ -d .git ]]; then
    print_status "Setting up git hooks..."
    mkdir -p .git/hooks
    
    # Pre-commit hook for code formatting
    cat > .git/hooks/pre-commit << 'EOF'
#!/bin/bash
# Format code before commit
find src -name "*.cpp" -o -name "*.h" -o -name "*.cu" -o -name "*.cuh" | xargs clang-format -i
git add -A
EOF
    chmod +x .git/hooks/pre-commit
fi

# Create development shortcuts
print_status "Creating development shortcuts..."
cat > ~/LEDWallProMixer/dev.sh << 'EOF'
#!/bin/bash
# Development helper script

case "$1" in
    "build")
        mkdir -p build && cd build
        cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Debug
        ninja -j$(nproc)
        ;;
    "release")
        mkdir -p build_release && cd build_release  
        cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release
        ninja -j$(nproc)
        ;;
    "clean")
        rm -rf build build_release
        ;;
    "test")
        cd build && ctest --verbose
        ;;
    "format")
        find src -name "*.cpp" -o -name "*.h" | xargs clang-format -i
        ;;
    *)
        echo "Usage: $0 {build|release|clean|test|format}"
        ;;
esac
EOF
chmod +x ~/LEDWallProMixer/dev.sh

# Performance optimizations
print_status "Applying performance optimizations..."

# Set GPU performance mode (if NVIDIA)
if command -v nvidia-smi >/dev/null 2>&1; then
    sudo nvidia-smi -pm 1
    print_status "NVIDIA GPU persistence mode enabled"
fi

# Increase file descriptor limits
echo 'fs.file-max = 65536' | sudo tee -a /etc/sysctl.conf
echo '* soft nofile 65536' | sudo tee -a /etc/security/limits.conf
echo '* hard nofile 65536' | sudo tee -a /etc/security/limits.conf

# Summary
echo
echo "=========================================="
echo "Development Environment Setup Complete!"
echo "=========================================="
echo
print_status "Installed components:"
echo "  ✓ Build tools (CMake, Ninja, GCC, Clang)"
echo "  ✓ Qt6 development packages"
echo "  ✓ FFmpeg libraries"
echo "  ✓ OpenGL libraries"
if command -v nvcc >/dev/null 2>&1; then
    echo "  ✓ CUDA Toolkit"
    echo "  ✓ TensorRT (if available)"
fi
echo "  ✓ Python development tools"
echo "  ✓ Development shortcuts"
echo
print_status "Next steps:"
echo "  1. Reboot your system (especially if CUDA was installed)"
echo "  2. Clone the LEDWall Pro Mixer repository"
echo "  3. Open the project in VSCode"
echo "  4. Run './dev.sh build' to compile"
echo
print_warning "Note: Download AI models manually - see docs for instructions"
echo

# Check if reboot is needed
if [[ -f /var/run/reboot-required ]]; then
    print_warning "System reboot is required to complete installation."
    read -p "Reboot now? (y/N): " -n 1 -r
    echo
    if [[ $REPLY =~ ^[Yy]$ ]]; then
        sudo reboot
    fi
fi