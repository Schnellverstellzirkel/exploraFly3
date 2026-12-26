#include "aircraftlight_glass.hpp"

namespace fly::wyvern {
void PaneShadow::create(const Gpu &gpu, Binding scene, Binding vertices, const Model &mesh,
                        uint32_t side) {
    first=mesh.inside;
    count=mesh.transparent-first;
    transfer.create(gpu,{side,side},VK_FORMAT_R16G16_SFLOAT,
                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
    depth.create(gpu,{side,side},VK_FORMAT_D16_UNORM,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    caster.graphics(gpu,"aircraftlight_glass.vert","aircraftlight_glass.frag",
                    {.color=transfer.format,.depth=depth.format,.cull=VK_CULL_MODE_NONE},
                    {scene,vertices},128);
}
void PaneShadow::record(VkCommandBuffer cmd, uint32_t frame, const void *parameters) {
    beginDrawing(cmd,&transfer,&depth,true);
    VkClearAttachment color{VK_IMAGE_ASPECT_COLOR_BIT,0,{}};
    VkClearRect full{{{0,0},transfer.extent},0,1};
    vkCmdClearAttachments(cmd,1,&color,1,&full);
    caster.bind(cmd,frame,parameters);
    vkCmdDrawIndexed(cmd,count,1,first,0,0);
    vkCmdEndRendering(cmd);
    transfer.transition(cmd,sampled);
}
} // namespace fly::wyvern
