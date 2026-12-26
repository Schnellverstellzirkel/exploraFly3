// Shared by GLSL and C++. Each chart gives the bounding rectangle of
// an agricultural cluster in the 2 m lidar grid. The four levels preserve
// a full zero border, including the texel between the two coarsest charts.
const int plotPitch = 2, plotLevels = 4;
const int plotGutter = 1 << (plotLevels - 1);
const int plotWestX = 512, plotWestY = 480, plotWestW = 208, plotWestH = 448;
const int plotEastX = 1024, plotEastY = 1216, plotEastW = 904, plotEastH = 832;
const int plotWestOffset = plotEastW + plotGutter;
const int plotWidth = plotWestOffset + plotWestW, plotHeight = plotEastH;
