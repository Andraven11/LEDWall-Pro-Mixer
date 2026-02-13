#!/usr/bin/env python3
"""
AI Model Converter for LEDWall Pro Mixer
Converts various AI model formats to TensorRT optimized engines
"""

import argparse
import os
import sys
from pathlib import Path
import json
import onnx
import tensorrt as trt
import numpy as np
from typing import Dict, Tuple, Optional

class ModelConverter:
    def __init__(self):
        self.logger = trt.Logger(trt.Logger.INFO)
        self.builder = trt.Builder(self.logger)
        
    def convert_pytorch_to_onnx(self, pytorch_model_path: str, onnx_path: str, 
                               input_shape: Tuple[int, ...]) -> bool:
        """Convert PyTorch model to ONNX format"""
        try:
            import torch
            
            print(f"Loading PyTorch model: {pytorch_model_path}")
            model = torch.load(pytorch_model_path, map_location='cpu')
            model.eval()
            
            # Create dummy input
            dummy_input = torch.randn(input_shape)
            
            print(f"Exporting to ONNX: {onnx_path}")
            torch.onnx.export(
                model,
                dummy_input,
                onnx_path,
                export_params=True,
                opset_version=17,
                do_constant_folding=True,
                input_names=['input'],
                output_names=['output'],
                dynamic_axes={
                    'input': {0: 'batch_size'},
                    'output': {0: 'batch_size'}
                }
            )
            
            # Verify ONNX model
            onnx_model = onnx.load(onnx_path)
            onnx.checker.check_model(onnx_model)
            print("ONNX model verified successfully")
            
            return True
            
        except Exception as e:
            print(f"Error converting PyTorch to ONNX: {e}")
            return False
    
    def optimize_onnx_model(self, onnx_path: str, optimized_path: str) -> bool:
        """Optimize ONNX model for inference"""
        try:
            from onnxruntime.tools import optimizer
            
            print(f"Optimizing ONNX model: {onnx_path}")
            
            # Apply optimizations
            optimizer.optimize_model(
                onnx_path,
                optimized_path,
                model_type='bert',  # Generic optimization
                num_heads=0,
                hidden_size=0,
                optimization_options=optimizer.OptimizationOptions(
                    enable_gelu=True,
                    enable_layer_norm=True,
                    enable_attention=True,
                    use_multi_head_attention=True,
                    enable_skip_layer_norm=True,
                    enable_embed_layer_norm=True,
                    enable_bias_skip_layer_norm=True,
                    enable_bias_gelu=True,
                    enable_gelu_approximation=True
                )
            )
            
            print("ONNX optimization completed")
            return True
            
        except Exception as e:
            print(f"Error optimizing ONNX model: {e}")
            return False
    
    def convert_onnx_to_tensorrt(self, onnx_path: str, engine_path: str,
                                precision: str = 'fp16', max_batch_size: int = 8,
                                max_workspace_size: int = 4) -> bool:
        """Convert ONNX model to TensorRT engine"""
        try:
            print(f"Converting ONNX to TensorRT: {onnx_path}")
            
            # Configure builder
            config = self.builder.create_builder_config()
            config.max_workspace_size = max_workspace_size * (1024 ** 3)  # GB to bytes
            
            # Set precision
            if precision == 'fp16':
                if self.builder.platform_has_fast_fp16:
                    config.set_flag(trt.BuilderFlag.FP16)
                    print("Using FP16 precision")
                else:
                    print("FP16 not supported, using FP32")
            elif precision == 'int8':
                if self.builder.platform_has_fast_int8:
                    config.set_flag(trt.BuilderFlag.INT8)
                    print("Using INT8 precision")
                else:
                    print("INT8 not supported, using FP32")
            
            # Create network
            network = self.builder.create_network(
                1 << int(trt.NetworkDefinitionCreationFlag.EXPLICIT_BATCH)
            )
            
            # Parse ONNX
            parser = trt.OnnxParser(network, self.logger)
            with open(onnx_path, 'rb') as model:
                if not parser.parse(model.read()):
                    print("Failed to parse ONNX model")
                    for error in range(parser.num_errors):
                        print(f"Error {error}: {parser.get_error(error)}")
                    return False
            
            # Set optimization profiles for dynamic shapes
            profile = self.builder.create_optimization_profile()
            
            # Get input tensor info
            input_tensor = network.get_input(0)
            input_shape = input_tensor.shape
            print(f"Input shape: {input_shape}")
            
            # Set dynamic shape ranges
            if input_shape[0] == -1:  # Dynamic batch size
                profile.set_shape(input_tensor.name,
                                 (1, *input_shape[1:]),  # min
                                 (max_batch_size // 2, *input_shape[1:]),  # opt
                                 (max_batch_size, *input_shape[1:]))  # max
                config.add_optimization_profile(profile)
            
            # Build engine
            print("Building TensorRT engine...")
            engine = self.builder.build_engine(network, config)
            
            if engine is None:
                print("Failed to build TensorRT engine")
                return False
            
            # Serialize and save engine
            print(f"Saving engine to: {engine_path}")
            with open(engine_path, 'wb') as f:
                f.write(engine.serialize())
            
            print("TensorRT engine created successfully")
            return True
            
        except Exception as e:
            print(f"Error converting to TensorRT: {e}")
            return False
    
    def benchmark_model(self, engine_path: str, input_shape: Tuple[int, ...],
                       num_iterations: int = 100) -> Dict:
        """Benchmark TensorRT engine performance"""
        try:
            import time
            import pycuda.driver as cuda
            import pycuda.autoinit
            
            print(f"Benchmarking engine: {engine_path}")
            
            # Load engine
            with open(engine_path, 'rb') as f:
                engine = trt.Runtime(self.logger).deserialize_cuda_engine(f.read())
            
            # Create execution context
            context = engine.create_execution_context()
            
            # Allocate buffers
            input_size = np.prod(input_shape) * np.dtype(np.float32).itemsize
            output_size = input_size  # Assume same size for simplicity
            
            h_input = cuda.pagelocked_empty(np.prod(input_shape), dtype=np.float32)
            h_output = cuda.pagelocked_empty(np.prod(input_shape), dtype=np.float32)
            
            d_input = cuda.mem_alloc(input_size)
            d_output = cuda.mem_alloc(output_size)
            
            # Create CUDA stream
            stream = cuda.Stream()
            
            # Warm up
            for _ in range(10):
                cuda.memcpy_htod_async(d_input, h_input, stream)
                context.execute_async_v2([int(d_input), int(d_output)], stream.handle)
                cuda.memcpy_dtoh_async(h_output, d_output, stream)
                stream.synchronize()
            
            # Benchmark
            times = []
            for _ in range(num_iterations):
                start_time = time.perf_counter()
                
                cuda.memcpy_htod_async(d_input, h_input, stream)
                context.execute_async_v2([int(d_input), int(d_output)], stream.handle)
                cuda.memcpy_dtoh_async(h_output, d_output, stream)
                stream.synchronize()
                
                end_time = time.perf_counter()
                times.append((end_time - start_time) * 1000)  # ms
            
            # Calculate statistics
            avg_time = np.mean(times)
            min_time = np.min(times)
            max_time = np.max(times)
            std_time = np.std(times)
            
            results = {
                'average_ms': avg_time,
                'min_ms': min_time,
                'max_ms': max_time,
                'std_ms': std_time,
                'fps': 1000.0 / avg_time,
                'iterations': num_iterations
            }
            
            print(f"Benchmark results:")
            print(f"  Average time: {avg_time:.3f} ms")
            print(f"  Min time: {min_time:.3f} ms")
            print(f"  Max time: {max_time:.3f} ms")
            print(f"  Std time: {std_time:.3f} ms")
            print(f"  Throughput: {results['fps']:.1f} FPS")
            
            return results
            
        except Exception as e:
            print(f"Error benchmarking model: {e}")
            return {}

class ModelRegistry:
    """Registry for AI models with metadata"""
    
    SUPPORTED_MODELS = {
        'realesrgan_4x': {
            'name': 'Real-ESRGAN 4x Upscaler',
            'input_shape': (1, 3, 256, 256),
            'output_shape': (1, 3, 1024, 1024),
            'scale_factor': 4,
            'type': 'upscaler',
            'pytorch_url': 'https://github.com/xinntao/Real-ESRGAN/releases/download/v0.1.0/RealESRGAN_x4plus.pth'
        },
        'fastdvdnet': {
            'name': 'FastDVDnet Video Denoiser',
            'input_shape': (1, 15, 256, 256),  # 5 frames * 3 channels
            'output_shape': (1, 3, 256, 256),
            'type': 'denoiser',
            'pytorch_url': 'https://github.com/m-tassano/fastdvdnet/raw/master/model.pth'
        },
        'u2net': {
            'name': 'U²-Net Background Remover',
            'input_shape': (1, 3, 320, 320),
            'output_shape': (1, 1, 320, 320),
            'type': 'segmentation',
            'pytorch_url': 'https://github.com/xuebinqin/U-2-Net/raw/master/saved_models/u2net/u2net.pth'
        },
        'gfpgan': {
            'name': 'GFPGAN Face Enhancer',
            'input_shape': (1, 3, 512, 512),
            'output_shape': (1, 3, 512, 512),
            'type': 'enhancement',
            'pytorch_url': 'https://github.com/TencentARC/GFPGAN/releases/download/v1.3.0/GFPGANv1.3.pth'
        }
    }
    
    @classmethod
    def get_model_info(cls, model_name: str) -> Optional[Dict]:
        """Get model information"""
        return cls.SUPPORTED_MODELS.get(model_name)
    
    @classmethod
    def list_models(cls) -> None:
        """List all supported models"""
        print("Supported AI Models:")
        print("-" * 50)
        for name, info in cls.SUPPORTED_MODELS.items():
            print(f"{name:15} - {info['name']} ({info['type']})")

def main():
    parser = argparse.ArgumentParser(description='AI Model Converter for LEDWall Pro Mixer')
    parser.add_argument('--model', required=True,
                       help='Model name or path to model file')
    parser.add_argument('--output-dir', default='./models',
                       help='Output directory for converted models')
    parser.add_argument('--precision', choices=['fp32', 'fp16', 'int8'], default='fp16',
                       help='TensorRT precision mode')
    parser.add_argument('--max-batch-size', type=int, default=8,
                       help='Maximum batch size for TensorRT engine')
    parser.add_argument('--max-workspace-size', type=int, default=4,
                       help='Maximum workspace size in GB')
    parser.add_argument('--benchmark', action='store_true',
                       help='Benchmark the converted model')
    parser.add_argument('--list-models', action='store_true',
                       help='List supported models')
    
    args = parser.parse_args()
    
    if args.list_models:
        ModelRegistry.list_models()
        return
    
    # Create output directory
    output_dir = Path(args.output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    
    converter = ModelConverter()
    
    # Check if model is in registry
    model_info = ModelRegistry.get_model_info(args.model)
    if model_info:
        print(f"Converting registered model: {model_info['name']}")
        
        # Use model name as base filename
        base_name = args.model
        input_shape = model_info['input_shape']
        
        # Assume PyTorch model exists or download it
        pytorch_path = output_dir / f"{base_name}.pth"
        if not pytorch_path.exists():
            print(f"PyTorch model not found: {pytorch_path}")
            print(f"Please download from: {model_info.get('pytorch_url', 'N/A')}")
            return
            
    else:
        # Custom model file
        model_path = Path(args.model)
        if not model_path.exists():
            print(f"Model file not found: {args.model}")
            return
            
        base_name = model_path.stem
        pytorch_path = model_path
        input_shape = (1, 3, 256, 256)  # Default shape
        print("Using default input shape (1, 3, 256, 256)")
        print("Specify correct shape in code if different")
    
    # Define output paths
    onnx_path = output_dir / f"{base_name}.onnx"
    optimized_onnx_path = output_dir / f"{base_name}_optimized.onnx"
    engine_path = output_dir / f"{base_name}_{args.precision}.trt"
    
    # Conversion pipeline
    print(f"\nStarting conversion pipeline for: {base_name}")
    print(f"Input shape: {input_shape}")
    print(f"Precision: {args.precision}")
    print(f"Output directory: {output_dir}")
    
    # Step 1: PyTorch to ONNX
    if not onnx_path.exists():
        if not converter.convert_pytorch_to_onnx(str(pytorch_path), str(onnx_path), input_shape):
            print("Failed to convert PyTorch to ONNX")
            return
    else:
        print(f"ONNX model already exists: {onnx_path}")
    
    # Step 2: Optimize ONNX
    if not optimized_onnx_path.exists():
        if not converter.optimize_onnx_model(str(onnx_path), str(optimized_onnx_path)):
            print("Failed to optimize ONNX model, using original")
            optimized_onnx_path = onnx_path
    else:
        print(f"Optimized ONNX model already exists: {optimized_onnx_path}")
    
    # Step 3: ONNX to TensorRT
    if not engine_path.exists():
        if not converter.convert_onnx_to_tensorrt(
            str(optimized_onnx_path), str(engine_path),
            args.precision, args.max_batch_size, args.max_workspace_size
        ):
            print("Failed to convert to TensorRT")
            return
    else:
        print(f"TensorRT engine already exists: {engine_path}")
    
    # Step 4: Benchmark if requested
    if args.benchmark:
        results = converter.benchmark_model(str(engine_path), input_shape)
        
        # Save benchmark results
        benchmark_path = output_dir / f"{base_name}_benchmark.json"
        with open(benchmark_path, 'w') as f:
            json.dump(results, f, indent=2)
        print(f"Benchmark results saved to: {benchmark_path}")
    
    # Create model metadata
    metadata = {
        'name': model_info['name'] if model_info else base_name,
        'type': model_info['type'] if model_info else 'unknown',
        'input_shape': input_shape,
        'precision': args.precision,
        'max_batch_size': args.max_batch_size,
        'files': {
            'pytorch': str(pytorch_path.name),
            'onnx': str(onnx_path.name),
            'optimized_onnx': str(optimized_onnx_path.name),
            'tensorrt': str(engine_path.name)
        }
    }
    
    metadata_path = output_dir / f"{base_name}_metadata.json"
    with open(metadata_path, 'w') as f:
        json.dump(metadata, f, indent=2)
    
    print(f"\nConversion completed successfully!")
    print(f"Model metadata: {metadata_path}")
    print(f"TensorRT Engine: {engine_path}")
    print(f"Ready for use in LEDWall Pro Mixer")

if __name__ == '__main__':
    main()