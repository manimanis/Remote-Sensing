# Guide d'utilisation — Remote-Sensing v2.0.0

## 1. Filtres disponibles

| Identifiant | Catégorie | Paramètres |
|---|---|---|
| `linear_expansion` | Legacy MFC | Expansion min/max par bande |
| `saturating_linear` | Legacy MFC | `low_p,high_p` (ex: `2,98`) |
| `logarithmic_expansion` | Legacy MFC | `x0,y0,x1,y1` |
| `exponential_expansion` | Legacy MFC | `x0,y0,x1,y1` |
| `piecewise_linear` | Legacy MFC | `x0,y0,x1,y1,...` |
| `gamma` | Moderne | `value,max_val` (ex: `gamma:1.6,255`) |
| `hist_eq` | Moderne | `bins,max_val` |
| `clahe` | Moderne | `tiles_x,tiles_y,clip_limit,bins,max_val` |
| `adaptive_contrast` | Moderne | `radius,strength,max_gain,max_val` |
| `sharpen` | Moderne | `amount,sigma,max_val` |
| `denoise` | Moderne | `gaussian\|median\|bilateral,radius,sigma_s,sigma_r,max_val` |
| `spectral_norm` | Moderne | `minmax\|percentile\|zscore,target_min,target_max,low_p,high_p` |

## 2. Pipeline reproductible JSON

Exemple (`examples/pipeline_forest_fire.json`) :

```json
{
  "input": "data/sample_forest_raw.bmp",
  "output": "data/sample_forest_batch_out.bmp",
  "calibration": "none",
  "atmospheric": "dos1",
  "dark_percentile": 1.0,
  "filters": [
    "denoise:bilateral,1,1.2,15",
    "spectral_norm:minmax,0,255",
    "clahe:8,8,2.2",
    "sharpen:0.7,1.0"
  ]
}
```

À chaque exécution, un fichier `<output>.pipeline.json` est généré avec :
- la version du pipeline (`2.0.0`) ;
- les modes de calibration et de correction atmosphérique ;
- la liste exacte des filtres appliqués ;
- les moyennes par bande en entrée et en sortie ;
- le temps d'exécution et le checksum déterministe FNV-64.

## 3. Métadonnées géographiques et GeoTIFF

Les images GeoTIFF conservent automatiquement :
- `ModelPixelScaleTag` (33550) : résolution spatiale ;
- `ModelTiepointTag` (33922) : origine géographique ;
- `GeoKeyDirectoryTag` (34735) : code EPSG (ex. `4326` WGS84, `32631` UTM 31N).

Un fichier sidecar `<image>.meta.json` permet en plus de transporter les métadonnées spectrales (longueur d'onde centrale, largeur de bande, gain/offset radiométrique, irradiance solaire, date d'acquisition, capteur) quel que soit le format d'image (BMP, PPM, PGM ou GeoTIFF).
