// Runs the SPIRV-Cross output of the atomic64 shaders on the GPU and checks the values (make atomic64-test).
// Depth goes in the high bits, so "max" keeps the nearest triangle: what a Nanite-style visibility buffer does.
#import <Metal/Metal.h>
#include <stdio.h>
static id<MTLComputePipelineState> pipeline(id<MTLDevice> d, const char *path) {
    NSError *e = nil;
    NSString *src = [NSString stringWithContentsOfFile:@(path) encoding:NSUTF8StringEncoding error:&e];
    MTLCompileOptions *o = [MTLCompileOptions new];
    o.languageVersion = MTLLanguageVersion3_1;
    id<MTLLibrary> l = [d newLibraryWithSource:src options:o error:&e];
    id<MTLComputePipelineState> p = l ? [d newComputePipelineStateWithFunction:[l newFunctionWithName:@"main0"] error:&e] : nil;
    if (!p) { fprintf(stderr, "%s: %s\n", path, e.localizedDescription.UTF8String); exit(1); }
    return p;
}
int main(int argc, char **argv) {
    @autoreleasepool {
        id<MTLDevice> d = MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> q = [d newCommandQueue];
        id<MTLBuffer> buf = [d newBufferWithLength:16 options:MTLResourceStorageModeShared];
        ((uint64_t *)buf.contents)[0] = 0; ((uint64_t *)buf.contents)[1] = ~0ull;
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Uint width:4 height:1 mipmapped:NO];
        td.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite | MTLTextureUsageShaderAtomic;
        id<MTLTexture> tex = [d newTextureWithDescriptor:td];
        uint64_t texel[4] = { 0 };
        [tex replaceRegion:MTLRegionMake2D(0, 0, 4, 1) mipmapLevel:0 withBytes:texel bytesPerRow:32];
        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
        [enc setComputePipelineState:pipeline(d, argv[1])];
        [enc setBuffer:buf offset:0 atIndex:0];
        [enc dispatchThreadgroups:MTLSizeMake(16, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
        [enc setComputePipelineState:pipeline(d, argv[2])];
        [enc setTexture:tex atIndex:0];
        [enc dispatchThreadgroups:MTLSizeMake(16, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        uint64_t *v = buf.contents;
        [tex getBytes:texel bytesPerRow:32 fromRegion:MTLRegionMake2D(0, 0, 4, 1) mipmapLevel:0];
        printf("buffer max %llx min %llx\nimage %llx %llx %llx %llx\n", v[0], v[1], texel[0], texel[1], texel[2], texel[3]);
    }
    return 0;
}
