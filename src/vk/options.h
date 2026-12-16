// SPDX-License-Identifier: MIT
#pragma once
enum md02_feature {
   MD02_NEON = 1u << 0,     /* Index min/max */
   MD02_TILER = 1u << 1,    /* Two-level tiler */
   MD02_VS_UBO = 1u << 2,   /* Extra vertex constants */
   MD02_REUSE = 1u << 3,    /* Experimental, disabled in m07 */
};
extern const unsigned md02_options;
static inline unsigned md02_tiler_mask(unsigned levels, unsigned normal)
{
   return (md02_options & MD02_TILER) && levels == 2 ? 0x0au : normal;
}
static inline unsigned md02_limit(int vertex)
{
   return vertex && (md02_options & MD02_VS_UBO) ? 64 : 32;
}
