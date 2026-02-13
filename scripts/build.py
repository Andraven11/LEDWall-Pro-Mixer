#!/usr/bin/env python3
"""
LEDWall Pro Mixer - Advanced Build Script
Cross-platform build automation with GPU optimization detection
"""

import os
import sys
import subprocess
import platform
import json
import argparse
import multiprocessing
from pathlib import Path

class Color:
    RED = '\033[0;31m'
    GREEN = '\033[0;32m'
    YELLOW = '\033[1;33m'
    BLUE = '\033[0;34m'
    PURPLE = '\033[0;35m'
    CYAN = '\033[0;36m'
    WHITE = '\033[1;37m'
    NC = '\033[0m'  # No Color

class Logger:
    @staticmethod
    def info(msg):
        print(f"{Color.GREEN}[INFO]{Color.NC} {msg}")
    
    @staticmethod
    def warning(msg):
        print(f"{Color.YELLOW}[WARNING]{Color.NC} {msg}")
    
    @staticmethod
    def error(msg):
        print(f"{Color.RED}[ERROR]{Color.NC} {msg}")
    
    @staticmethod
    def success(msg):
        print(f"{Color.GREEN}[SUCCESS]{Color.NC} {msg}")

class GPUDetector:
    @staticmethod
    def detect_nvidia():
        """Detect NVIDIA GPU and return compute capability"""
        try:
            result = subprocess.run(['nvidia-smi', '--query-gpu=compute_cap', '--format=csv,noheader,nounits'], 
                                  capture_output=True, text=True, check=True)
            compute_caps = result.stdout.strip().split('\n')
            if compute_caps:
                # Convert to CUDA architecture
                cap = compute_caps[0].replace('.', '')
                if cap.startswith('8'):
                    return '89'  # RTX 40xx series
                elif cap.startswith('7'):
                    return '75'  # RTX 20xx/30xx series
                elif cap.startswith('6'):
                    return '61'  # GTX 10xx series
                else:
                    return '75'  # Default fallback
        except (subprocess.CalledProcessError, FileNotFoundError):
            pass
        return None
    
    @staticmethod
    def detect_amd():
        """Detect AMD GPU"""
        try:
            result = subprocess.run(['rocm-smi', '--showproductname'], 
                                  capture_output=True, text=True, check=True)
            return 'rocm' in result.stdout.lower()
        except (subprocess.CalledProcessError, FileNotFoundError):
            return False
    
    @staticmethod
    def detect_intel():
        """Detect Intel GPU"""
        if platform.system() == "Linux":
            return os.path.exists('/dev/dri')
        return False

class BuildSystem:
    def __init__(self, args):
        self.args = args
        self.root_dir = Path(__file__).parent.parent
        self.build_dir = self.root_dir / f"build_{args.config.lower()}"
        self.install_dir = self.root_dir / "install"
        
        # Detect system
        self.system = platform.system()
        self.cpu_count = multiprocessing.cpu_count()
        
        # Detect GPU
        self.gpu_arch = GPUDetector.detect_nvidia()
        self.has_amd = GPUDetector.detect_amd()
        self.has_intel = GPUDetector.detect_intel()
        
        Logger.info(f"Build System: {self.system}")
        Logger.info(f"CPU Cores: {self.cpu_count}")
        if self.gpu_arch:
            Logger.info(f"NVIDIA GPU detected, CUDA architecture: {self.gpu_arch}")
        if self.has_amd:
            Logger.info("AMD GPU detected (ROCm support)")
        if self.has_intel:
            Logger.info("Intel GPU detected")
    
    def check_dependencies(self):
        """Check for required build dependencies"""
        Logger.info("Checking build dependencies...")
        
        required_tools = ['cmake', 'git']
        if self.system == "Linux":
            required_tools.extend(['ninja', 'pkg-config'])
        
        missing = []
        for tool in required_tools:
            try:
                subprocess.run([tool, '--version'], capture_output=True, check=True)
            except (subprocess.CalledProcessError, FileNotFoundError):
                missing.append(tool)
        
        if missing:
            Logger.error(f"Missing required tools: {', '.join(missing)}")
            if self.system == "Linux":
                Logger.info("Install with: sudo apt install " + " ".join(missing))
            return False
        
        # Check for CUDA if GPU detected
        if self.gpu_arch:
            try:
                subprocess.run(['nvcc', '--version'], capture_output=True, check=True)
                Logger.info("CUDA compiler found")
            except (subprocess.CalledProcessError, FileNotFoundError):
                Logger.warning("NVIDIA GPU detected but CUDA not found")
                self.gpu_arch = None
        
        # Check for Qt
        qt_found = False
        qt_paths = [
            "/usr/lib/x86_64-linux-gnu/qt6",
            "/opt/Qt/6.6.0/gcc_64",
            "C:/Qt/6.6.0/msvc2022_64"
        ]
        
        for qt_path in qt_paths:
            if os.path.exists(qt_path):
                Logger.info(f"Qt6 found at: {qt_path}")
                qt_found = True
                break
        
        if not qt_found:
            Logger.warning("Qt6 not found in standard locations")
        
        return True
    
    def setup_build_dir(self):
        """Setup build directory"""
        if self.args.clean and self.build_dir.exists():
            Logger.info("Cleaning previous build...")
            import shutil
            shutil.rmtree(self.build_dir)
        
        self.build_dir.mkdir(exist_ok=True)
        Logger.info(f"Build directory: {self.build_dir}")
    
    def generate_cmake_args(self):
        """Generate CMake configuration arguments"""
        args = [
            'cmake',
            str(self.root_dir),
            f'-DCMAKE_BUILD_TYPE={self.args.config}',
            f'-DCMAKE_INSTALL_PREFIX={self.install_dir}'
        ]
        
        # Generator selection
        if self.system == "Linux":
            args.append('-GNinja')
        elif self.system == "Windows":
            args.extend(['-G', 'Visual Studio 17 2022', '-A', 'x64'])
        
        # CUDA settings
        if self.gpu_arch:
            args.extend([
                f'-DCUDA_ARCHITECTURES={self.gpu_arch}',
                '-DCUDA_FAST_MATH=ON',
                '-DUSE_TENSORRT=ON',
                '-DUSE_NVENC=ON',
                '-DUSE_NVDEC=ON'
            ])
        else:
            args.extend([
                '-DUSE_TENSORRT=OFF',
                '-DUSE_NVENC=OFF', 
                '-DUSE_NVDEC=OFF'
            ])
        
        # Optimization flags
        if self.args.config == "Release":
            args.extend([
                '-DENABLE_CUDA_OPTIMIZATION=ON',
                '-DENABLE_AVX2=ON',
                '-DENABLE_OPENMP=ON'
            ])
        
        # Custom CMake arguments
        if self.args.cmake_args:
            args.extend(self.args.cmake_args.split())
        
        return args
    
    def configure(self):
        """Run CMake configuration"""
        Logger.info("Configuring CMake...")
        
        cmake_args = self.generate_cmake_args()
        Logger.info(f"CMake args: {' '.join(cmake_args[1:])}")
        
        try:
            subprocess.run(cmake_args, cwd=self.build_dir, check=True)
            Logger.success("CMake configuration successful")
            return True
        except subprocess.CalledProcessError as e:
            Logger.error(f"CMake configuration failed: {e}")
            return False
    
    def build(self):
        """Run the build"""
        Logger.info("Building LEDWall Pro Mixer...")
        
        build_args = [
            'cmake',
            '--build', '.',
            '--config', self.args.config,
            '--parallel', str(self.args.jobs or self.cpu_count)
        ]
        
        if self.args.verbose:
            build_args.append('--verbose')
        
        try:
            subprocess.run(build_args, cwd=self.build_dir, check=True)
            Logger.success("Build successful")
            return True
        except subprocess.CalledProcessError as e:
            Logger.error(f"Build failed: {e}")
            return False
    
    def install(self):
        """Install the application"""
        if not self.args.install:
            return True
            
        Logger.info("Installing application...")
        
        install_args = [
            'cmake',
            '--install', '.',
            '--config', self.args.config
        ]
        
        try:
            subprocess.run(install_args, cwd=self.build_dir, check=True)
            Logger.success(f"Installation successful: {self.install_dir}")
            return True
        except subprocess.CalledProcessError as e:
            Logger.error(f"Installation failed: {e}")
            return False
    
    def run_tests(self):
        """Run tests if requested"""
        if not self.args.test:
            return True
            
        Logger.info("Running tests...")
        
        test_args = ['ctest', '--verbose', '--parallel', str(self.cpu_count)]
        
        try:
            subprocess.run(test_args, cwd=self.build_dir, check=True)
            Logger.success("All tests passed")
            return True
        except subprocess.CalledProcessError as e:
            Logger.error(f"Tests failed: {e}")
            return False
    
    def performance_test(self):
        """Run performance validation"""
        if not self.args.perf_test or self.args.config != "Release":
            return True
            
        Logger.info("Running performance validation...")
        
        exe_name = "LEDWallProMixer.exe" if self.system == "Windows" else "LEDWallProMixer"
        exe_path = self.build_dir / exe_name
        
        if not exe_path.exists():
            exe_path = self.install_dir / "bin" / exe_name
        
        if exe_path.exists():
            try:
                subprocess.run([str(exe_path), '--validate-performance', '--exit'], 
                             timeout=30, check=True)
                Logger.success("Performance validation passed")
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                Logger.warning("Performance validation failed or timed out")
        else:
            Logger.warning("Executable not found for performance test")
        
        return True
    
    def generate_build_info(self):
        """Generate build information file"""
        build_info = {
            "timestamp": subprocess.check_output(['date', '+%Y-%m-%d %H:%M:%S']).decode().strip(),
            "system": self.system,
            "config": self.args.config,
            "gpu_arch": self.gpu_arch,
            "cpu_count": self.cpu_count,
            "git_commit": self._get_git_commit(),
            "cmake_args": " ".join(self.generate_cmake_args()[1:])
        }
        
        with open(self.build_dir / "build_info.json", 'w') as f:
            json.dump(build_info, f, indent=2)
    
    def _get_git_commit(self):
        """Get current git commit hash"""
        try:
            return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD'], 
                                         cwd=self.root_dir).decode().strip()
        except subprocess.CalledProcessError:
            return "unknown"
    
    def run(self):
        """Run the complete build process"""
        Logger.info("=" * 50)
        Logger.info("LEDWall Pro Mixer - Advanced Build System")
        Logger.info("=" * 50)
        
        steps = [
            ("Checking dependencies", self.check_dependencies),
            ("Setting up build directory", self.setup_build_dir),
            ("Configuring CMake", self.configure),
            ("Building", self.build),
            ("Installing", self.install),
            ("Running tests", self.run_tests),
            ("Performance validation", self.performance_test),
            ("Generating build info", self.generate_build_info)
        ]
        
        for step_name, step_func in steps:
            Logger.info(f"\n--- {step_name} ---")
            if not step_func():
                Logger.error(f"Failed at step: {step_name}")
                return False
        
        Logger.success("\n" + "=" * 50)
        Logger.success("Build completed successfully!")
        Logger.success("=" * 50)
        
        # Print summary
        Logger.info(f"Configuration: {self.args.config}")
        Logger.info(f"Build directory: {self.build_dir}")
        if self.args.install:
            Logger.info(f"Install directory: {self.install_dir}")
        if self.gpu_arch:
            Logger.info(f"GPU optimization: CUDA {self.gpu_arch}")
        
        return True

def main():
    parser = argparse.ArgumentParser(description='LEDWall Pro Mixer Build System')
    parser.add_argument('--config', choices=['Debug', 'Release'], default='Release',
                       help='Build configuration')
    parser.add_argument('--clean', action='store_true',
                       help='Clean build directory before building')
    parser.add_argument('--install', action='store_true',
                       help='Install after building')
    parser.add_argument('--test', action='store_true',
                       help='Run tests after building')
    parser.add_argument('--perf-test', action='store_true',
                       help='Run performance validation (Release only)')
    parser.add_argument('-j', '--jobs', type=int,
                       help='Number of parallel build jobs')
    parser.add_argument('--verbose', action='store_true',
                       help='Verbose build output')
    parser.add_argument('--cmake-args',
                       help='Additional CMake arguments')
    
    args = parser.parse_args()
    
    build_system = BuildSystem(args)
    success = build_system.run()
    
    sys.exit(0 if success else 1)

if __name__ == '__main__':
    main()