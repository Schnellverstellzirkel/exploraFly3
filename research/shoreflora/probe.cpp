#include "views.hpp"
#include "survey.hpp"
#include "lakes.hpp"
#include <cstdio>

using namespace fly;

struct Field {
    Terrain t;
    Survey s;
    Lakes l;
    View view;
    unsigned k = 0;

    explicit Field(const char *name) : view(reference(name)) {
        if (std::string_view(name) == "tafjord") {
            t.loadSurvey(view.map);
        } else {
            t.load({&view.map, 1}, 1);
        }
        k = unsigned(t.regions.at(0, 0));
        s.read(t);
        l.find(t);
    }

    struct Stats {
        double range{}, height{}, slope{}, vegetation{}, snow{}, crowns{}, light{}, x{}, y{},
            water{}, pixel{};
        int count{};
        double shortest = 1e10;

        void show() {
            double scale = 1. / std::max(count, 1);
            printf("n=%d slant min %.1fm mean %.1fm %.2fm/px x,y,z (%.1f,%.1f,%.1f) slope %.1f° "
                   "veg %.2f snow %.2f crown %.2f reflection %.2f lake %.2f\n",
                   count, shortest, range * scale, pixel * scale, x * scale, y * scale,
                   height * scale, slope * scale, vegetation * scale, snow * scale, crowns * scale,
                   light * scale, water * scale);
        }
    };

    void patch(int i0, int j0, int w, int h) {
        Camera c = view.scene.camera;
        Lens lens = c.lens(double(view.extent.width) / view.extent.height);
        Stats a;
        for (int j = j0; j < j0 + h; j += 4) {
            for (int i = i0; i < i0 + w; i += 4) {
                auto r = lens.ray((2 * i + 1.) / view.extent.width - 1.,
                                  (2 * j + 1.) / view.extent.height - 1.);
                for (int d = 1; d < 15000; d += 2) {
                    auto p = c.eye + r * d;
                    p.z += (r.x * r.x + r.y * r.y) * d * d / (2 * 6371000.);
                    if (p.z > t.ground(p)) {
                        continue;
                    }
                    auto cell = (p - t.origin) / gridStep;
                    if (cell.x < 0 || cell.y < 0 || cell.x >= t.width || cell.y >= t.height) {
                        break;
                    }
                    int q = int(cell.x) + int(cell.y) * t.width;
                    if (q < 0 || q >= int(s.cells[k].size())) {
                        break;
                    }
                    auto v = s.cells[k][q];
                    a.count++;
                    a.shortest = std::min(a.shortest, double(d));
                    a.range += d;
                    a.height += p.z;
                    a.slope += deg(std::atan(length(t.gradient(p.x, p.y))));
                    a.vegetation += ((v >> 4) & 15) / 15.;
                    a.snow += ((v >> 8) & 15) / 15.;
                    a.crowns += (v >> 12) / 15.;
                    a.light += (v & 15) / 15.;
                    a.x += p.x;
                    a.y += p.y;
                    a.water += l.water[q] / 255.;
                    a.pixel += 2. * lens.up.w * dot(r, c.axes.forward) * d / view.extent.height;
                    break;
                }
            }
        }
        printf("%d %d %d %d ", i0, j0, w, h);
        a.show();
    }
};

int main() {
    {
        Field f("vatn");
        f.patch(10, 828, 364, 230);
        f.patch(4, 651, 336, 213);
        f.patch(2, 1070, 328, 202);
        f.patch(80, 930, 60, 55);
        f.patch(412, 1210, 132, 67);
    }
    {
        Field f("olden");
        f.patch(330, 374, 284, 174);
        f.patch(388, 399, 116, 94);
        f.patch(186, 492, 202, 128);
        f.patch(168, 583, 300, 188);
    }
    {
        Field f("tafjord");
        f.patch(421, 540, 248, 172);
        f.patch(552, 724, 167, 210);
        f.patch(82, 581, 221, 117);
        f.patch(445, 697, 132, 147);
    }
}
