#include "cover.hpp"

int main(int argc, char **argv) try {
    using namespace source;
    TIFFSetWarningHandler(nullptr);
    Canopy canopy;
    Spectra old(oldX, oldY);
    auto model = train(old, canopy);
    const std::string choice = argc > 1 ? argv[1] : "all";
    if (choice == "all" || choice == "olden") {
        generate("assets/olden.efh", "assets/olden.veg", old, Spectra(oldX, oldY, true), canopy,
                 model);
    }
    if (choice == "all" || choice == "fjord") {
        generate("assets/fjord.efh", "assets/fjord.veg", Spectra(fjordX, fjordY),
                 Spectra(fjordX, fjordY, true), canopy, model);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
