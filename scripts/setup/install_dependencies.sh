#!/bin/bash

# LEDWall Pro Mixer - Complete Dependencies Installation Script
# Automated setup for Ubuntu 22.04 LTS development environment

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

print_header() {
    echo -e "${BLUE}======================================${NC}"
    echo -e "${BLUE} LEDWall Pro Mixer - Dependencies Setup${NC}"  
    echo -e "${BLUE}======================================${NC}"
}

print_section() {
    echo -e "\n${YELLOW}--- $1 ---${NC}"
}

print_info() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

check_ubuntu_version() {
    if [[ ! -f /etc/lsb-release ]] || ! grep -q "Ubuntu 22.04" /etc/lsb-release; then
        print_warning "This script is optimized for Ubuntu 22.04 LTS"
        print_warning "Some packages may not be available on other versions"
        read -p "Continue anyway? (y/N): " -n 1 -r
        echo
        if [[ ! $REPLY =~ ^[Yy]$ ]]; then
            exit 1
        fi
    fi
}

update_system() {
    print_section "Updating System Packages"
    sudo apt update
    sudo apt upgrade -y
    print_info "System updated successfully"
}

install_build_tools() {
    print_section "Installing Build Tools"
    
    local packages=(
        "build-essential"
        "cmake"
        "ninja-build"
        "git"
        "curl"
        "wget"
        "pkg-config"
        "clang-format"
        "clang-tidy"
        "gdb"
        "valgrind"
        "ccache"
        "distcc"
    )
    
    sudo apt install -y "${packages[@]}"
    print_info "Build tools installed successfully"
}

install_qt6() {
    print_section "Installing Qt6 Development Environment"
    
    local qt_packages=(
        "qt6-base-dev"
        "qt6-base-dev-tools"
        "qt6-multimedia-dev"
        "qt6-declarative-dev"
        "qt6-tools-dev"
        "qt6-tools-dev-tools"
        "qt6-wayland-dev"
        "qml6-module-qtquick"
        "qml6-module-qtquick-controls2"
        "qml6-module-qtquick-layouts"
        "qml6-module-qtquick-window2"
        "qml6-module-qtmultimedia"
    )
    
    sudo apt install -y "${qt_packages[@]}"
    print_info "Qt6 development packages installed"
}

install_multimedia_libs() {
    print_section "Installing Multimedia Libraries"
    
    local multimedia_packages=(
        "libavcodec-dev"
        "libavformat-dev"
        "libavutil-dev"
        "libswscale-dev"
        "libavfilter-dev"
        "libavdevice-dev"
        "libavresample-dev"
        "ffmpeg"
        "x264"
        "x265"
        "libvpx-dev"
        "libaom-dev"
    )
    
    sudo apt install -y "${multimedia_packages[@]}"
    print_info "Multimedia libraries installed"
}

install_graphics_libs() {
    print_section "Installing Graphics Libraries"
    
    local graphics_packages=(
        "libgl1-mesa-dev"
        "libglu1-mesa-dev"
        "libglew-dev"
        "libglfw3-dev"
        "libxrandr-dev"
        "libxinerama-dev"
        "libxcursor-dev"
        "libxi-dev"
        "mesa-utils"
        "mesa-vulkan-drivers"
        "vulkan-tools"
        "vulkan-validationlayers-dev"
        "libvulkan-dev"
    )
    
    sudo apt install -y "${graphics_packages[@]}"
    print_info "Graphics libraries installed"
}

install_audio_libs() {
    print_section "Installing Audio Libraries"
    
    local audio_packages=(
        "libasound2-dev"
        "libpulse-dev"
        "libjack-jackd2-dev"
        "portaudio19-dev"
        "libsndfile1-dev"
        "libfftw3-dev"
        "libsamplerate0-dev"
    )
    
    sudo apt install -y "${audio_packages[@]}"
    print_info "Audio libraries installed"
}

install_cuda() {
    print_section "Installing NVIDIA CUDA Toolkit"
    
    # Check for NVIDIA GPU
    if ! lspci | grep -i nvidia > /dev/null; then
        print_warning "No NVIDIA GPU detected. Skipping CUDA installation."
        return
    fi
    
    print_info "NVIDIA GPU detected. Installing CUDA Toolkit..."
    
    # Remove old CUDA installations
    sudo apt remove --purge -y cuda* nvidia-cuda-toolkit || true
    
    # Add NVIDIA package repository
    wget https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2204/x86_64/cuda-keyring_1.0-1_all.deb
    sudo dpkg -i cuda-keyring_1.0-1_all.deb
    sudo apt update
    
    # Install CUDA Toolkit
    sudo apt install -y cuda-toolkit-12-3 cuda-drivers-545
    
    # Add CUDA to PATH
    {
        echo '# CUDA Toolkit'
        echo 'export PATH=/usr/local/cuda/bin:$PATH'
        echo 'export LD_LIBRARY_PATH=/usr/local/cuda/lib64:$LD_LIBRARY_PATH'
        echo 'export CUDA_HOME=/usr/local/cuda'
        echo ''
    } >> ~/.bashrc
    
    # Apply immediately
    export PATH=/usr/local/cuda/bin:$PATH
    export LD_LIBRARY_PATH=/usr/local/cuda/lib64:$LD_LIBRARY_PATH
    export CUDA_HOME=/usr/local/cuda
    
    print_info "CUDA Toolkit installed. Reboot recommended."
    
    # Clean up
    rm -f cuda-keyring_1.0-1_all.deb
}

install_tensorrt() {
    print_section "Installing TensorRT"
    
    if ! command -v nvcc >/dev/null 2>&1; then
        print_warning "CUDA not found. Skipping TensorRT installation."
        return
    fi
    
    # Add NVIDIA machine learning repository
    sudo apt install -y software-properties-common
    sudo add-apt-repository -y "deb https://developer.download.nvidia.com/compute/machine-learning/repos/ubuntu2204/x86_64/ /"
    
    # Import GPG key
    wget -O - https://developer.download.nvidia.com/compute/machine-learning/repos/ubuntu2204/x86_64/7fa2af80.pub | sudo apt-key add -
    sudo apt update
    
    # Install TensorRT
    sudo apt install -y tensorrt python3-libnvinfer-dev
    
    print_info "TensorRT installed successfully"
}

install_python_deps() {
    print_section "Installing Python Development Environment"
    
    # Install Python and pip
    sudo apt install -y python3-dev python3-pip python3-venv python3-wheel
    
    # Upgrade pip
    python3 -m pip install --user --upgrade pip
    
    # Install essential Python packages
    local python_packages=(
        "numpy"
        "opencv-python"
        "pillow"
        "onnx"
        "onnxruntime-gpu"
        "torch"
        "torchvision"
        "torchaudio"
        "matplotlib"
        "scikit-image"
        "scipy"
        "pycuda"
    )
    
    print_info "Installing Python packages..."
    python3 -m pip install --user "${python_packages[@]}"
    
    print_info "Python development environment installed"
}

install_network_libs() {
    print_section "Installing Network Libraries"
    
    local network_packages=(
        "libcurl4-openssl-dev"
        "libssl-dev"
        "libwebsocketpp-dev"
        "librtmp-dev"
        "libsrtp2-dev"
        "libnice-dev"
        "gstreamer1.0-tools"
        "gstreamer1.0-plugins-base"
        "gstreamer1.0-plugins-good"
        "gstreamer1.0-plugins-bad"
        "gstreamer1.0-libav"
        "libgstreamer1.0-dev"
        "libgstreamer-plugins-base1.0-dev"
    )
    
    sudo apt install -y "${network_packages[@]}"
    print_info "Network libraries installed"
}

setup_performance_optimizations() {
    print_section "Applying Performance Optimizations"
    
    # Increase file descriptor limits
    echo 'fs.file-max = 65536' | sudo tee -a /etc/sysctl.conf
    echo '* soft nofile 65536' | sudo tee -a /etc/security/limits.conf
    echo '* hard nofile 65536' | sudo tee -a /etc/security/limits.conf
    
    # Optimize kernel parameters for real-time applications
    {
        echo '# Real-time optimizations for LEDWall Pro Mixer'
        echo 'vm.swappiness=1'
        echo 'kernel.sched_rt_runtime_us=-1'
        echo 'kernel.sched_rt_period_us=1000000'
        echo 'net.core.rmem_max=134217728'
        echo 'net.core.wmem_max=134217728'
    } | sudo tee -a /etc/sysctl.conf
    
    # Enable real-time scheduling for audio group
    sudo groupadd -f audio
    sudo usermod -a -G audio $USER
    
    # Create systemd service for GPU performance
    if command -v nvidia-smi >/dev/null 2>&1; then
        sudo tee /etc/systemd/system/gpu-performance.service > /dev/null << 'EOF'
[Unit]
Description=GPU Performance Mode
After=multi-user.target

[Service]
Type=oneshot
ExecStart=/usr/bin/nvidia-smi -pm 1
ExecStart=/usr/bin/nvidia-smi --auto-boost-default=DISABLED
RemainAfterExit=yes

[Install]
WantedBy=multi-user.target
EOF
        
        sudo systemctl enable gpu-performance.service
        print_info "GPU performance service configured"
    fi
    
    print_info "Performance optimizations applied"
}

create_project_structure() {
    print_section "Creating Project Structure"
    
    local project_dirs=(
        "$HOME/LEDWallProMixer"
        "$HOME/LEDWallProMixer/models"
        "$HOME/LEDWallProMixer/samples" 
        "$HOME/LEDWallProMixer/logs"
        "$HOME/LEDWallProMixer/cache"
        "$HOME/LEDWallProMixer/config"
        "$HOME/LEDWallProMixer/plugins"
    )
    
    for dir in "${project_dirs[@]}"; do
        mkdir -p "$dir"
    done
    
    # Create development helper script
    cat > "$HOME/LEDWallProMixer/dev-helper.sh" << 'EOF'
#!/bin/bash
# LEDWall Pro Mixer Development Helper

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

case "$1" in
    "setup")
        echo "Setting up development environment..."
        cd "$PROJECT_DIR"
        mkdir -p build logs cache
        ;;
    "build-debug")
        echo "Building debug version..."
        cd "$PROJECT_DIR"
        cmake -B build -DCMAKE_BUILD_TYPE=Debug -G Ninja
        ninja -C build
        ;;
    "build-release")
        echo "Building release version..."
        cd "$PROJECT_DIR"
        cmake -B build_release -DCMAKE_BUILD_TYPE=Release -G Ninja
        ninja -C build_release
        ;;
    "clean")
        echo "Cleaning build directories..."
        cd "$PROJECT_DIR"
        rm -rf build build_release
        ;;
    "test")
        echo "Running tests..."
        cd "$PROJECT_DIR/build"
        ctest --verbose
        ;;
    "models")
        echo "Setting up AI models..."
        cd "$PROJECT_DIR"
        python3 tools/ai_model_converter.py --list-models
        ;;
    *)
        echo "LEDWall Pro Mixer Development Helper"
        echo "Usage: $0 {setup|build-debug|build-release|clean|test|models}"
        ;;
esac
EOF
    
    chmod +x "$HOME/LEDWallProMixer/dev-helper.sh"
    
    print_info "Project structure created at $HOME/LEDWallProMixer"
}

install_vscode_extensions() {
    print_section "Installing VSCode Extensions"
    
    if ! command -v code >/dev/null 2>&1; then
        print_warning "VSCode not found. Install VSCode first, then run extensions manually:"
        echo "Recommended extensions:"
        echo "  - ms-vscode.cpptools"
        echo "  - ms-vscode.cmake-tools"
        echo "  - nvidia.nsight-vscode-edition"
        echo "  - slevesque.shader"
        return
    fi
    
    local extensions=(
        "ms-vscode.cpptools"
        "ms-vscode.cmake-tools"
        "ms-vscode.cpptools-extension-pack"
        "nvidia.nsight-vscode-edition"
        "slevesque.shader"
        "raczzalan.webgl-glsl-editor"
        "ms-python.python"
        "ms-vscode.hexeditor"
        "twxs.cmake"
        "jeff-hykin.better-cpp-syntax"
    )
    
    for ext in "${extensions[@]}"; do
        print_info "Installing VSCode extension: $ext"
        code --install-extension "$ext" || true
    done
    
    print_info "VSCode extensions installed"
}

verify_installation() {
    print_section "Verifying Installation"
    
    local tools_to_verify=(
        "cmake:cmake --version"
        "ninja:ninja --version"
        "gcc:gcc --version"
        "pkg-config:pkg-config --version"
        "qmake:qmake --version"
        "ffmpeg:ffmpeg -version"
    )
    
    if command -v nvcc >/dev/null 2>&1; then
        tools_to_verify+=("nvcc:nvcc --version")
    fi
    
    local failed_tools=()
    
    for tool_check in "${tools_to_verify[@]}"; do
        IFS=':' read -r tool_name tool_command <<< "$tool_check"
        if $tool_command >/dev/null 2>&1; then
            print_info "✓ $tool_name"
        else
            print_error "✗ $tool_name"
            failed_tools+=("$tool_name")
        fi
    done
    
    if [[ ${#failed_tools[@]} -eq 0 ]]; then
        print_info "All tools verified successfully!"
        return 0
    else
        print_error "Failed tools: ${failed_tools[*]}"
        return 1
    fi
}

print_summary() {
    print_section "Installation Summary"
    
    echo -e "${GREEN}Installation completed!${NC}"
    echo
    echo "Installed components:"
    echo "  ✓ Build tools (CMake, Ninja, GCC)"
    echo "  ✓ Qt6 development environment"
    echo "  ✓ Multimedia libraries (FFmpeg, codecs)"
    echo "  ✓ Graphics libraries (OpenGL, Vulkan)"
    echo "  ✓ Audio libraries (ALSA, PulseAudio, JACK)"
    
    if command -v nvcc >/dev/null 2>&1; then
        echo "  ✓ NVIDIA CUDA Toolkit"
        if dpkg -l | grep tensorrt >/dev/null 2>&1; then
            echo "  ✓ TensorRT"
        fi
    fi
    
    echo "  ✓ Python development environment"
    echo "  ✓ Network libraries"
    echo "  ✓ Performance optimizations"
    echo "  ✓ Project structure"
    
    echo
    echo -e "${YELLOW}Next steps:${NC}"
    echo "1. Reboot your system (recommended for driver updates)"
    echo "2. Clone the LEDWall Pro Mixer repository"
    echo "3. Open project in VSCode"
    echo "4. Run build script or use cmake directly"
    echo
    echo -e "${YELLOW}Quick start:${NC}"
    echo "  cd ~/LEDWallProMixer"
    echo "  ./dev-helper.sh setup"
    echo "  ./dev-helper.sh build-debug"
    echo
    
    if [[ -f /var/run/reboot-required ]]; then
        print_warning "System reboot is required for GPU drivers."
        read -p "Reboot now? (y/N): " -n 1 -r
        echo
        if [[ $REPLY =~ ^[Yy]$ ]]; then
            sudo reboot
        fi
    fi
}

main() {
    print_header
    
    check_ubuntu_version
    update_system
    install_build_tools
    install_qt6
    install_multimedia_libs
    install_graphics_libs
    install_audio_libs
    install_cuda
    install_tensorrt
    install_python_deps
    install_network_libs
    setup_performance_optimizations
    create_project_structure
    install_vscode_extensions
    
    if verify_installation; then
        print_summary
    else
        print_error "Some components failed to install. Please check the logs above."
        exit 1
    fi
}

# Run main function
main "$@"