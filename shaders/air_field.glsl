// The last sample layer fades into the spherical sky. Height in km.
const float fieldHeight=8.;
float fieldLayer(float h,float layers){
    return (.5+(layers-1.)*sqrt(h/fieldHeight))/layers;
}
