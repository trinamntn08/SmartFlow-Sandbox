#pragma once

// Spacing and sizes that the workspace panels share, in pixels.
namespace smartflow::metrics
{
inline constexpr int tightSpacing{4};   // between tools that belong together, and above and below a header
inline constexpr int controlSpacing{6}; // between the controls of a row or a column
inline constexpr int sectionSpacing{8}; // at the edge of a panel and between groups of controls
inline constexpr int pageMargin{16};    // around the contents of a popup or a page
inline constexpr int panelGap{7};       // between two panels, and the width of a divider
inline constexpr int controlHeight{32}; // the least height of a control in the toolbar or the run settings
} // namespace smartflow::metrics
