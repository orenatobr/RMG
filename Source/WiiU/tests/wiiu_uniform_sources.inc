// generated from the program 39 final GLSL dump (scratchpad p39_final_glsl.txt) and a rect VS of program 11
static const char *kProg39VS = R"RMGUNI(#version 330 core 
# define IN in
# define OUT out
uniform lowp vec2 uVertexOffset; 
const lowp float screenSizeDims = 640.0;
IN highp vec4 aPosition;										
IN lowp vec4 aColor;											
IN lowp float aNumLights;										
IN highp vec4 aModify;											
IN highp vec2 aBaryCoords;										
																
uniform lowp int uFogUsage;									
uniform mediump vec2 uFogScale;								
uniform mediump vec2 uScreenCoordsScale;						
uniform mediump vec2 uVTrans;									
uniform mediump vec2 uVScale;									
uniform mediump vec2 uAdjustTrans;								
uniform mediump vec2 uAdjustScale;								
																
lowp float vNumLights;										
lowp vec4 vShadeColor;										
highp vec4 vBaryCoords;									
noperspective OUT lowp vec4 vShadeColorNoperspective;
																
void main()													
{																
  gl_Position = aPosition;										
  vShadeColor = aColor;										
  vNumLights = aNumLights;										
  if ((aModify[0]) != 0.0) {									
    gl_Position.xy *= gl_Position.w;							
  }															
  else {														
    gl_Position.xy = gl_Position.xy * uVScale.xy + uVTrans.xy * gl_Position.ww; 
    gl_Position.xy = floor(gl_Position.xy * vec2(4.0)) * vec2(0.25); 
    gl_Position.xy = gl_Position.xy * uAdjustScale + gl_Position.ww * uAdjustTrans; 
  }															
  if ((aModify[1]) != 0.0) 									
    gl_Position.z *= gl_Position.w;							
  if ((aModify[3]) != 0.0)										
    vNumLights = 0.0;											
  if (uFogUsage > 0) {											
    lowp float fp;												
    if (aPosition.z < -aPosition.w && aModify[1] == 0.0)		
      fp = -uFogScale.s + uFogScale.t;							
    else														
      fp = aPosition.z/aPosition.w*uFogScale.s + uFogScale.t;	
    fp = clamp(fp, 0.0, 1.0);									
    if (uFogUsage == 1)										
      vShadeColor.a = fp;										
    else														
      vShadeColor.rgb = vec3(fp);								
  }															
  vBaryCoords = vec4(aBaryCoords, 1.0 - aBaryCoords.x - aBaryCoords.y, 0.5); 
  vShadeColorNoperspective = vShadeColor;							
  gl_ClipDistance[0] = gl_Position.w - gl_Position.z;	
 gl_Position.xy += uVertexOffset * vec2(gl_Position.w);		
 gl_Position.xy -= vec2(0.5*screenSizeDims) * gl_Position.ww;	
 gl_Position.xy /= vec2(0.5*screenSizeDims);					
} 
)RMGUNI";
static const char *kProg39FS = R"RMGUNI(#version 330 core 
# define IN in
# define OUT out
# define texture2D texture
  #define STVEC(pos) (step(float(pos), vec4(0.5,1.5,2.5,3.5)) - step(float(pos), vec4(-0.5,0.5,1.5,2.5))) 
const mediump int mipmapTileWidth = 256;
uniform lowp vec4 uFogColor;	
uniform lowp vec4 uCenterColor;
uniform lowp vec4 uScaleColor;	
uniform lowp vec4 uBlendColor;	
uniform lowp vec4 uEnvColor;	
uniform lowp vec4 uPrimColor;	
uniform lowp float uPrimLod;	
uniform lowp float uK4;		
uniform lowp float uK5;		
uniform lowp int uAlphaCompareMode;	
uniform lowp ivec2 uFbMonochrome;		
uniform lowp ivec2 uFbFixedAlpha;		
uniform lowp int uEnableAlphaTest;		
uniform lowp int uCvgXAlpha;			
uniform lowp int uAlphaCvgSel;			
uniform lowp float uAlphaTestValue;	
uniform lowp int uDepthSource;			
uniform highp float uPrimDepth;		
uniform mediump vec2 uScreenScale;		
uniform lowp int uScreenSpaceTriangle;	
uniform lowp int uCvgDest; 
uniform lowp int uBlendAlphaMode; 
lowp float cvg; 
uniform lowp ivec4 uBlendMux1;		
uniform lowp int uForceBlendCycle1;
uniform sampler2D uDepthTex;		
uniform lowp int uAlphaDitherMode;	
uniform lowp int uColorDitherMode;	
uniform lowp int uRenderTarget;	
uniform mediump vec2 uDepthScale;	
noperspective IN lowp vec4 vShadeColorNoperspective;	
OUT lowp vec4 fragColor;								
lowp vec4 fragColor1;									
#define LAST_FRAG_COLOR vec4(0.0)						
#define LAST_FRAG_ALPHA 1.0							
uniform lowp ivec4 uBlendMux2;
uniform lowp int uForceBlendCycle2;
void colorDither(in lowp vec3 _threshold, inout lowp vec3 _color);
void alphaDither(in lowp float _threshold, inout lowp float _alpha);
lowp vec3 snoiseRGB();
lowp float snoiseA();
lowp float snoise();
highp float writeDepth();
void main() 
{			 
  highp float fragDepth = writeDepth(); 
  lowp vec4 vec_color, combined_color;		
  lowp float alpha1, alpha2;				
  lowp vec3 color1, color2, input_color;	
  lowp vec4 shadeColor = vShadeColorNoperspective;	
#define WRAP(x, low, high) mod((x)-(low), (high)-(low)) + (low) 
  #define MUXA(pos) dot(muxA, STVEC(pos))									
  #define MUXB(pos) dot(muxB, STVEC(pos))									
  #define MUXPM(pos) muxPM*(STVEC(pos))									
  #define MUXF(pos) dot(muxF, STVEC(pos))									
  lowp vec4 lastFragColor = LAST_FRAG_COLOR;								
  lowp float lastFragAlpha = LAST_FRAG_ALPHA;								
  lowp mat4 muxPM = mat4(vec4(0.0), lastFragColor, uBlendColor, uFogColor); 
  lowp vec4 muxA = vec4(0.0, uFogColor.a, shadeColor.a, 0.0);				
  lowp vec4 muxB = vec4(0.0, lastFragAlpha, 1.0, 0.0);				
  lowp vec4 muxF = vec4(0.0, 1.0, 0.0, 0.0);								
  lowp vec4 muxp, muxm, srcColor1, srcColor2;								
  lowp float muxa, muxb, dstFactor1, dstFactor2, muxaf, muxbf;				
cvg = 1.0; 

  input_color = shadeColor.rgb;
  vec_color = vec4(input_color, shadeColor.a);
  alpha1 = (vec_color.a );
  alpha1 = WRAP(alpha1, -0.51,1.51); 
  if (uEnableAlphaTest != 0) {							
    lowp float alphaTestValue = (uAlphaCompareMode == 3) ? snoise() : uAlphaTestValue;	
    lowp float alphaValue;								
    if ((uAlphaCvgSel != 0) && (uCvgXAlpha == 0)) {	
      alphaValue = 0.125;								
    } else {											
      alphaValue = clamp(alpha1, 0.0, 1.0);			
    }													
    if (alphaValue < alphaTestValue) discard;			
  }													
  color1 = mix(uPrimColor.rgb,vec3(1.0),uEnvColor.rgb);
 color1 = WRAP(color1, -0.51, 1.51); 
  combined_color = vec4(color1, alpha1);
  alpha2 = (combined_color.a )*uEnvColor.a;
  if (uCvgXAlpha != 0 && alpha2 < 0.125) discard;
  color2 = (combined_color.rgb )*vec_color.rgb;
  lowp vec4 cmbRes = vec4(color2, alpha2);
  lowp vec4 wrappedColor = WRAP(cmbRes, -0.51, 1.51); 
  lowp vec4 clampedColor = clamp(wrappedColor, 0.0, 1.0); 
  if (uColorDitherMode == 2) {											
    colorDither(snoiseRGB(), clampedColor.rgb);						
  }																	
  if (uAlphaDitherMode == 2) {											
    alphaDither(snoiseA(), clampedColor.a);							
  }																	
if (uCvgXAlpha != 0) cvg *= clampedColor.a;
if (uAlphaCvgSel != 0) clampedColor.a = cvg; 
  srcColor1 = vec4(0.0);									
  dstFactor1 = 0.0;										
  muxPM[0] = clampedColor;									
  muxA[0] = clampedColor.a;								
  muxa = MUXA(uBlendMux1[1]);								
  muxB[0] = 1.0 - muxa;									
  muxb = MUXB(uBlendMux1[3]);								
  muxp = MUXPM(uBlendMux1[0]);								
  muxm = MUXPM(uBlendMux1[2]);								
  muxaf = MUXF(uBlendMux1[0]);								
  muxbf = MUXF(uBlendMux1[2]);								
  if (uForceBlendCycle1 != 0) {							
    srcColor1 = muxp * muxa + muxm * muxb;					
    dstFactor1 = muxaf * muxa + muxbf * muxb;				
    srcColor1 = clamp(srcColor1, 0.0, 1.0);				
  } else {													
    srcColor1 = muxp;										
    dstFactor1 = muxaf;									
  }														
  fragColor = srcColor1;	
  fragColor1 = vec4(dstFactor1);							
  srcColor2 = vec4(0.0);									
  dstFactor2 = 0.0;										
  muxPM[0] = srcColor1;									
  muxa = MUXA(uBlendMux2[1]);								
  muxB[0] = 1.0 - muxa;									
  muxb = MUXB(uBlendMux2[3]);								
  muxp = MUXPM(uBlendMux2[0]);								
  muxm = MUXPM(uBlendMux2[2]);								
  muxF[0] = dstFactor1;									
  muxaf = MUXF(uBlendMux2[0]);								
  muxbf = MUXF(uBlendMux2[2]);								
  if (uForceBlendCycle2 != 0) {							
    srcColor2 = muxp * muxa + muxm * muxb;					
    dstFactor2 = muxaf * muxa + muxbf * muxb;				
    srcColor2 = clamp(srcColor2, 0.0, 1.0);				
  } else {													
    srcColor2 = muxp;										
    dstFactor2 = muxaf;									
  }														
  fragColor = srcColor2;	
  fragColor1 = vec4(dstFactor2);							
fragColor.a = clampedColor.a;
  if (uRenderTarget == 1) {					
    fragDepth = fragColor.r;					
  } else if (uRenderTarget == 2) {				
    ivec2 coord = ivec2(gl_FragCoord.xy);		
    if (fragDepth >= texelFetch(uDepthTex, coord, 0).r) discard;	
    fragDepth = fragColor.r;					
  }											
  gl_FragDepth = fragDepth;	
} 

uniform mediump float uNoiseSeed;						
lowp float snoise()									
{														
  highp vec2 coord = floor(gl_FragCoord.xy/uScreenScale);
  highp vec3 p3 = vec3(uNoiseSeed, coord);				
  p3 = fract(p3 * .1031);								
  p3 += dot(p3, p3.zyx + 31.32);						
  return fract((p3.x + p3.y) * p3.z);					
}														
void quantizeRGB(inout lowp vec3 _color)				
{														
     _color.rgb = round(_color.rgb * 32.0)/32.0;		
}														
void quantizeA(inout lowp float _alpha)				
{														
     _alpha = round(_alpha * 32.0)/32.0;				
}														
void colorDither(in lowp vec3 _noise, inout lowp vec3 _color)
{															
  mediump vec3 threshold = 7.0 / 255.0 * (_noise - 0.5);	
  _color = clamp(_color + threshold,0.0,1.0);				
  quantizeRGB(_color);										
}															
void alphaDither(in lowp float _noise, inout lowp float _alpha)
{															
  mediump float threshold = 7.0 / 255.0 * (_noise - 0.5);	
  _alpha = clamp(_alpha + threshold,0.0,1.0);				
  quantizeA(_alpha);										
}															
lowp vec3 snoiseRGB()									
{														
  lowp float mult = 1.0;								
  highp vec2 coord = floor(mult * (gl_FragCoord.xy/uScreenScale));
  highp vec3 p3 = vec3(uNoiseSeed, coord);					
  p3 = fract(p3 * vec3(.1031, .1030, .0973));				
  p3 += dot(p3, p3.yxz+33.33);								
  return fract((p3.xxy + p3.yxx)*p3.zyx);					
}															
lowp float snoiseA()									
{														
  lowp float mult = 1.0;								
														
  highp vec2 coord = floor(mult * (gl_FragCoord.xy/uScreenScale));
  highp vec3 p3 = vec3(uNoiseSeed, coord);				
  p3 = fract(p3 * .1031);								
  p3 += dot(p3, p3.zyx + 31.32);						
  return fract((p3.x + p3.y) * p3.z);					
}														
highp float writeDepth()						        									
{																							
  if (uDepthSource != 0) return uPrimDepth;												
  return clamp((gl_FragCoord.z * 2.0 - 1.0) * uDepthScale.s + uDepthScale.t, 0.0, 1.0);	
}																							
)RMGUNI";
static const char *kRectVS = R"RMGUNI(#define IN in
#define OUT out
IN highp vec4 aRectPosition;
IN highp vec2 aBaryCoords;
uniform lowp vec2 uVertexOffset;
uniform lowp vec4 uRectColor;
out lowp vec4 vShadeColor;
noperspective OUT lowp vec4 vShadeColorNoperspective;
void main()
{
  gl_Position = aRectPosition;
  vShadeColor = uRectColor;
  vShadeColorNoperspective = uRectColor;
}
)RMGUNI";
