#version 330 core

// Vertex attributes
layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec2 aTexCoord;
layout (location = 2) in vec3 aNormal;
layout (location = 3) in vec4 aColor;

// Instance data for multi-layer rendering
layout (location = 4) in mat4 aInstanceMatrix;
layout (location = 8) in vec4 aInstanceColor;
layout (location = 9) in vec4 aInstanceParams; // x: opacity, y: blend_mode, z: layer_id, w: effect_mask

// Uniform buffers — bindings set in C++ via glUniformBlockBinding()
layout (std140) uniform CameraData {
    mat4 projectionMatrix;
    mat4 viewMatrix;
    mat4 viewProjectionMatrix;
    vec3 cameraPosition;
    float cameraFov;
};

layout (std140) uniform TransformData {
    mat4 modelMatrix;
    mat4 normalMatrix;
    mat4 mvpMatrix;
    vec3 scale;
    float rotation;
};

layout (std140) uniform LayerData {
    vec4 layerRect;        // x, y, width, height in normalized coordinates
    vec4 layerTransform;   // translate_x, translate_y, rotate, scale
    vec4 layerParams;      // opacity, blend_mode, z_order, flags
    vec4 layerColor;       // tint color
};

// Output to fragment shader
out VS_OUT {
    vec2 texCoord;
    vec3 worldPos;
    vec3 viewPos;
    vec3 normal;
    vec4 color;
    vec4 instanceColor;
    float opacity;
    flat int layerId;
    flat int blendMode;
    vec4 clipSpacePos;
} vs_out;

// Vertex shader for LED wall pixel mapping
out VS_LED_OUT {
    vec2 ledCoord;         // LED panel coordinate (0-1)
    vec2 pixelCoord;       // Individual pixel coordinate
    vec3 worldPos3D;       // 3D position for curved/angled walls
    float brightness;      // Per-pixel brightness adjustment
    vec4 calibrationData;  // Color calibration coefficients
} vs_led_out;

void main() {
    // Calculate final transformation matrix
    mat4 finalMatrix = viewProjectionMatrix * modelMatrix;
    
    // Handle instanced rendering
    mat4 instanceMatrix = aInstanceMatrix;
    vec4 instanceColor = aInstanceColor;
    vec4 instanceParams = aInstanceParams;
    
    // Apply layer transformation
    vec4 localPos = vec4(aPosition, 1.0);
    
    // Apply layer scaling and rotation
    float layerRotation = layerTransform.z;
    float layerScale = layerTransform.w;
    vec2 layerTranslate = layerTransform.xy;
    
    // Rotation matrix
    float cosR = cos(layerRotation);
    float sinR = sin(layerRotation);
    mat2 rotationMatrix = mat2(cosR, -sinR, sinR, cosR);
    
    // Apply transformations
    vec2 rotatedPos = rotationMatrix * localPos.xy;
    rotatedPos *= layerScale;
    rotatedPos += layerTranslate;
    
    localPos.xy = rotatedPos;
    
    // Apply instance transformation if available
    if (instanceMatrix != mat4(0.0)) {
        localPos = instanceMatrix * localPos;
    }
    
    // Final world position
    vec4 worldPos = modelMatrix * localPos;
    vs_out.worldPos = worldPos.xyz;
    
    // View space position
    vec4 viewPos = viewMatrix * worldPos;
    vs_out.viewPos = viewPos.xyz;
    
    // Final clip space position
    gl_Position = projectionMatrix * viewPos;
    vs_out.clipSpacePos = gl_Position;
    
    // Transform normal
    vs_out.normal = normalize((normalMatrix * vec4(aNormal, 0.0)).xyz);
    
    // Pass through texture coordinates
    vs_out.texCoord = aTexCoord;
    
    // Color handling
    vs_out.color = aColor * layerColor;
    vs_out.instanceColor = instanceColor;
    
    // Layer parameters
    vs_out.opacity = layerParams.x * instanceParams.x;
    vs_out.layerId = int(instanceParams.z);
    vs_out.blendMode = int(instanceParams.y);
    
    // LED Wall specific calculations
    if (layerParams.w > 0.5) { // LED wall flag
        // Calculate LED panel coordinates
        vec2 panelSize = vec2(512.0, 512.0); // Standard LED panel resolution
        vs_led_out.ledCoord = vs_out.texCoord;
        vs_led_out.pixelCoord = vs_out.texCoord * panelSize;
        
        // 3D positioning for curved/angled LED walls
        vs_led_out.worldPos3D = vs_out.worldPos;
        
        // Brightness adjustment based on viewing angle
        vec3 viewDir = normalize(cameraPosition - vs_out.worldPos);
        float viewAngle = dot(vs_out.normal, viewDir);
        vs_led_out.brightness = clamp(viewAngle, 0.3, 1.0);
        
        // Color calibration data (to be filled by calibration system)
        vs_led_out.calibrationData = vec4(1.0, 1.0, 1.0, 1.0); // R, G, B, gamma
    }
}