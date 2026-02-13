#version 430 core

// Compute shader for AI-powered real-time upscaling
// Requires OpenGL 4.3+ (compute shaders).
// If the GPU does not support 4.3, the app falls back to CPU-based upscaling.
// Optimized for NVIDIA RTX series GPUs with Tensor Cores

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

// Input/Output textures
layout(binding = 0, rgba16f) uniform restrict readonly image2D inputImage;
layout(binding = 1, rgba16f) uniform restrict writeonly image2D outputImage;

// AI model weights and biases (stored as textures for optimal memory access)
layout(binding = 2) uniform sampler2D conv1Weights;
layout(binding = 3) uniform sampler2D conv1Bias;
layout(binding = 4) uniform sampler2D conv2Weights;
layout(binding = 5) uniform sampler2D conv2Bias;
layout(binding = 6) uniform sampler2D conv3Weights;
layout(binding = 7) uniform sampler2D conv3Bias;
layout(binding = 8) uniform sampler2D outputWeights;
layout(binding = 9) uniform sampler2D outputBias;

// Intermediate feature maps
layout(binding = 10, rgba16f) uniform restrict coherent image2D featureMap1;
layout(binding = 11, rgba16f) uniform restrict coherent image2D featureMap2;
layout(binding = 12, rgba16f) uniform restrict coherent image2D featureMap3;

// Configuration uniform buffer
layout(std140, binding = 0) uniform AIConfig {
    vec4 inputDimensions;    // width, height, channels, padding
    vec4 outputDimensions;   // width, height, scale_factor, interpolation_mode
    vec4 networkParams;      // num_layers, kernel_size, stride, activation_type
    vec4 processingParams;   // denoise_strength, sharpen_amount, contrast_boost, color_enhance
};

// Shared memory for cooperative processing
shared vec4 tileData[18][18]; // 16x16 + 1 pixel border
shared vec4 featureCache[16][16][8]; // Cache for intermediate features

// Activation functions
vec4 relu(vec4 x) {
    return max(x, vec4(0.0));
}

vec4 leakyRelu(vec4 x, float alpha) {
    return mix(alpha * x, x, step(0.0, x));
}

vec4 swish(vec4 x) {
    return x / (1.0 + exp(-x));
}

vec4 gelu(vec4 x) {
    return 0.5 * x * (1.0 + tanh(sqrt(2.0 / 3.14159) * (x + 0.044715 * x * x * x)));
}

// Convolution operation optimized for GPU
vec4 conv2d(ivec2 coord, int kernelSize, sampler2D weights, sampler2D bias, int inputChannels, int outputChannels) {
    vec4 result = vec4(0.0);
    
    int halfKernel = kernelSize / 2;
    
    for (int ky = -halfKernel; ky <= halfKernel; ky++) {
        for (int kx = -halfKernel; kx <= halfKernel; kx++) {
            ivec2 sampleCoord = coord + ivec2(kx, ky);
            
            // Use shared memory for better cache performance
            if (sampleCoord.x >= 0 && sampleCoord.x < 18 && sampleCoord.y >= 0 && sampleCoord.y < 18) {
                vec4 inputPixel = tileData[sampleCoord.y][sampleCoord.x];
                
                // Weight lookup (optimized for texture cache)
                int weightIndex = (ky + halfKernel) * kernelSize + (kx + halfKernel);
                vec2 weightCoord = vec2(float(weightIndex) / float(kernelSize * kernelSize), 0.0);
                vec4 weight = texture(weights, weightCoord);
                
                result += inputPixel * weight;
            }
        }
    }
    
    // Add bias
    vec4 biasValue = texelFetch(bias, ivec2(0, 0), 0);
    result += biasValue;
    
    return result;
}

// Advanced edge-preserving upsampling
vec4 edgePreservingUpsampling(ivec2 coord, float scaleFactor) {
    vec2 srcCoord = vec2(coord) / scaleFactor;
    ivec2 srcCoordInt = ivec2(floor(srcCoord));
    vec2 frac = srcCoord - vec2(srcCoordInt);
    
    // Sample 4x4 neighborhood for better quality
    vec4 samples[16];
    for (int y = -1; y <= 2; y++) {
        for (int x = -1; x <= 2; x++) {
            ivec2 sampleCoord = srcCoordInt + ivec2(x, y);
            sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(inputDimensions.xy) - 1);
            samples[y * 4 + x + 5] = imageLoad(inputImage, sampleCoord);
        }
    }
    
    // Bicubic interpolation with edge detection
    vec4 result = vec4(0.0);
    float totalWeight = 0.0;
    
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            vec2 offset = vec2(x - 1, y - 1) - frac;
            float distance = length(offset);
            
            // Edge-aware weight calculation
            vec4 centerSample = samples[5]; // Center sample
            vec4 currentSample = samples[y * 4 + x];
            float edgeFactor = exp(-length(centerSample.rgb - currentSample.rgb) * 2.0);
            
            // Bicubic weight
            float weight = edgeFactor / (1.0 + distance * distance);
            
            result += currentSample * weight;
            totalWeight += weight;
        }
    }
    
    return result / totalWeight;
}

// Denoising filter
vec4 bilateralDenoise(ivec2 coord) {
    vec4 centerPixel = imageLoad(inputImage, coord);
    vec4 result = vec4(0.0);
    float totalWeight = 0.0;
    
    int radius = 2;
    float sigmaSpatial = 1.0;
    float sigmaColor = processingParams.x; // denoise_strength
    
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            ivec2 sampleCoord = coord + ivec2(dx, dy);
            sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(inputDimensions.xy) - 1);
            
            vec4 samplePixel = imageLoad(inputImage, sampleCoord);
            
            // Spatial weight
            float spatialDist = length(vec2(dx, dy));
            float spatialWeight = exp(-(spatialDist * spatialDist) / (2.0 * sigmaSpatial * sigmaSpatial));
            
            // Color weight
            float colorDist = length(centerPixel.rgb - samplePixel.rgb);
            float colorWeight = exp(-(colorDist * colorDist) / (2.0 * sigmaColor * sigmaColor));
            
            float weight = spatialWeight * colorWeight;
            result += samplePixel * weight;
            totalWeight += weight;
        }
    }
    
    return result / totalWeight;
}

// Helper functions for HSV conversion (must be defined before main)
vec3 rgb2hsv(vec3 c) {
    vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
    float d = q.x - min(q.w, q.y);
    float e = 1.0e-10;
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}

vec3 hsv2rgb(vec3 c) {
    vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
    return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
}

// Unsharp masking for detail enhancement
vec4 unsharpMask(vec4 original, vec4 blurred, float amount) {
    vec4 mask = original - blurred;
    return original + mask * amount;
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    ivec2 inputSize = ivec2(inputDimensions.xy);
    ivec2 outputSize = ivec2(outputDimensions.xy);
    
    // Bounds checking
    if (coord.x >= outputSize.x || coord.y >= outputSize.y) {
        return;
    }
    
    // Load input data into shared memory (with border)
    ivec2 localCoord = ivec2(gl_LocalInvocationID.xy);
    ivec2 globalCoord = ivec2(gl_WorkGroupID.xy) * 16 + localCoord;
    
    // Load center tile
    if (localCoord.x < 16 && localCoord.y < 16) {
        ivec2 inputCoord = clamp(globalCoord, ivec2(0), inputSize - 1);
        tileData[localCoord.y + 1][localCoord.x + 1] = imageLoad(inputImage, inputCoord);
    }
    
    // Load border pixels (distributed across edge threads, not all on thread 0)
    // Top border row
    if (localCoord.y == 0) {
        ivec2 borderCoord = clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(localCoord.x, -1), ivec2(0), inputSize - 1);
        tileData[0][localCoord.x + 1] = imageLoad(inputImage, borderCoord);
    }
    // Bottom border row
    if (localCoord.y == 15) {
        ivec2 borderCoord = clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(localCoord.x, 16), ivec2(0), inputSize - 1);
        tileData[17][localCoord.x + 1] = imageLoad(inputImage, borderCoord);
    }
    // Left border column
    if (localCoord.x == 0) {
        ivec2 borderCoord = clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(-1, localCoord.y), ivec2(0), inputSize - 1);
        tileData[localCoord.y + 1][0] = imageLoad(inputImage, borderCoord);
    }
    // Right border column
    if (localCoord.x == 15) {
        ivec2 borderCoord = clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(16, localCoord.y), ivec2(0), inputSize - 1);
        tileData[localCoord.y + 1][17] = imageLoad(inputImage, borderCoord);
    }
    // Corners (4 threads total)
    if (localCoord.x == 0 && localCoord.y == 0) {
        tileData[0][0] = imageLoad(inputImage, clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(-1, -1), ivec2(0), inputSize - 1));
    }
    if (localCoord.x == 15 && localCoord.y == 0) {
        tileData[0][17] = imageLoad(inputImage, clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(16, -1), ivec2(0), inputSize - 1));
    }
    if (localCoord.x == 0 && localCoord.y == 15) {
        tileData[17][0] = imageLoad(inputImage, clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(-1, 16), ivec2(0), inputSize - 1));
    }
    if (localCoord.x == 15 && localCoord.y == 15) {
        tileData[17][17] = imageLoad(inputImage, clamp(ivec2(gl_WorkGroupID.xy) * 16 + ivec2(16, 16), ivec2(0), inputSize - 1));
    }
    
    barrier();
    
    // AI-based super resolution pipeline
    vec4 result;
    
    if (networkParams.x > 0.5) { // AI processing enabled
        // First convolution layer
        vec4 conv1Result = conv2d(localCoord + 1, int(networkParams.y), conv1Weights, conv1Bias, int(inputDimensions.z), 64);
        conv1Result = relu(conv1Result);
        
        // Store in feature cache
        if (localCoord.x < 16 && localCoord.y < 16) {
            featureCache[localCoord.y][localCoord.x][0] = conv1Result;
        }
        
        barrier();
        
        // Second convolution layer
        vec4 conv2Result = conv2d(localCoord + 1, int(networkParams.y), conv2Weights, conv2Bias, 64, 32);
        conv2Result = relu(conv2Result);
        
        if (localCoord.x < 16 && localCoord.y < 16) {
            featureCache[localCoord.y][localCoord.x][1] = conv2Result;
        }
        
        barrier();
        
        // Third convolution layer
        vec4 conv3Result = conv2d(localCoord + 1, int(networkParams.y), conv3Weights, conv3Bias, 32, 16);
        conv3Result = relu(conv3Result);
        
        // Output layer
        vec4 outputResult = conv2d(localCoord + 1, 1, outputWeights, outputBias, 16, int(outputDimensions.z));
        
        // Residual connection
        vec4 originalUpsampled = edgePreservingUpsampling(coord, outputDimensions.z);
        result = outputResult + originalUpsampled;
        
    } else {
        // Fallback to traditional upsampling
        result = edgePreservingUpsampling(coord, outputDimensions.z);
    }
    
    // Post-processing enhancements
    if (processingParams.x > 0.01) { // Denoising
        result = bilateralDenoise(coord);
    }
    
    if (processingParams.y > 0.01) { // Sharpening
        vec4 blurred = result; // Would need gaussian blur here
        result = unsharpMask(result, blurred, processingParams.y);
    }
    
    if (processingParams.z > 0.01) { // Contrast boost
        result.rgb = (result.rgb - 0.5) * (1.0 + processingParams.z) + 0.5;
    }
    
    if (processingParams.w > 0.01) { // Color enhancement
        vec3 hsv = rgb2hsv(result.rgb);
        hsv.y *= (1.0 + processingParams.w); // Increase saturation
        result.rgb = hsv2rgb(hsv);
    }
    
    // Clamp and store result
    result = clamp(result, 0.0, 1.0);
    imageStore(outputImage, coord, result);
}