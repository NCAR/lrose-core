/* *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* */
/* ** Copyright UCAR (c) 1990 - 2016                                         */
/* ** University Corporation for Atmospheric Research (UCAR)                 */
/* ** National Center for Atmospheric Research (NCAR)                        */
/* ** Boulder, Colorado, USA                                                 */
/* ** BSD licence applies - redistribution and use in source and binary      */
/* ** forms, with or without modification, are permitted provided that       */
/* ** the following conditions are met:                                      */
/* ** 1) If the software is modified to produce derivative works,            */
/* ** such modified software should be clearly marked, so as not             */
/* ** to confuse it with the version available from UCAR.                    */
/* ** 2) Redistributions of source code must retain the above copyright      */
/* ** notice, this list of conditions and the following disclaimer.          */
/* ** 3) Redistributions in binary form must reproduce the above copyright   */
/* ** notice, this list of conditions and the following disclaimer in the    */
/* ** documentation and/or other materials provided with the distribution.   */
/* ** 4) Neither the name of UCAR nor the names of its contributors,         */
/* ** if any, may be used to endorse or promote products derived from        */
/* ** this software without specific prior written permission.               */
/* ** DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND WITHOUT ANY EXPRESS  */
/* ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED      */
/* ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.    */
/* *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* */
//////////////////////////////////////////////////////////////////////////////
// Class for Lucid global data.
// This is a singleton.
//////////////////////////////////////////////////////////////////////////////
 
#ifndef GLOBAL_DATA_HH
#define GLOBAL_DATA_HH

#include <QPaintDevice>

#include "Constants.hh"
#include "Params.hh"
#include <toolsa/mem.h>
#include <rapformats/coord_export.h>
#include <Mdv/MdvxProj.hh>

class ProductMgr;
class WindManager;
class MdvReader;

/////////////////////////////////////////////////////////////////
// enums

typedef enum wind_marker_t {
  ARROWS = 1,           // Centered Arrow
  TUFT = 2,             // Trailing Tuft
  BARB = 3,             // Simple Wind Barb - N Hemisphere
  VECTOR = 4,           // Arrow with base at data point
  TICKVECTOR = 5,       // Arrow with base at data point with time ticks
  LABELEDBARB = 6,      // Labeled Wind Barb N. Hemisphere 
  METBARB = 7,          // Barb labeled like upper air charts, hemisphere correct 
  BARB_SH = 8,          // S. Hemisphere Simple Barb
  LABELEDBARB_SH = 9    // S. Hemisphere Labeled Barb
} wind_marker_;

// Methods of rendering Gridded false colored data

typedef enum {
  POLYGONS = 0,
  FILLED_CONTOURS = 1,
  NONE = 2
} render_method_t;
 
/////////////////////////////////////////////////////////////////
// worker classes

class vert_spacing_t {    /* Vertical Spacing Information */
public:
  vert_spacing_t()
  {
    min = 0.0;
    cent = 0.0;
    max = 0.0;
  }
  double min;
  double cent;
  double max;
};

typedef struct {
  double lat;
  double lon;
} world_pt_t;

class draw_dim_t { /* Drawable dimensions */
public:
  draw_dim_t() {
    x_pos = 0;
    y_pos = 0;
    width = 0;
    height = 0;
    depth = 0;
    closed = 0;
  }
  int x_pos;
  int y_pos;
  int width;
  int height;
  int depth;
  int closed;
};

///////////////////////////////////////////////////////////////
// Wind Vectors

class wind_data_t {

public:

  wind_data_t() {
    active = 0;
    scale = 0;
    marker_type = ARROWS;      
    line_width = 0;
    units_scale_factor = 0;
    data_units_scale_to_mps = 1;
    reference_speed = 0;
    wind_u = NULL;
    wind_v = NULL;
    wind_w = NULL;
    data_info = NULL;
    MEM_zero(color_name);
    units_label = NULL;
  }
  
  int active;       /* if True - draw wind features (vectors) */
  int scale;
  wind_marker_t marker_type;      
  int line_width;

  double units_scale_factor;
  double data_units_scale_to_mps;
  double reference_speed;

  MdvReader *wind_u;
  MdvReader *wind_v;
  MdvReader *wind_w;
  
  char *data_info; /* Data source info string */
  char color_name[Constants::NAME_LENGTH];  /* Color name*/
  const char *units_label;  /* Color name*/
  
};

/////////////////////////////////////////////////////////////////////
// data layers

class earth_data_t
{
public:
  earth_data_t() {
    terrain_active = 0;
    basemap_active = 0;
    terr = nullptr;
    basemap = nullptr;
  }
  int terrain_active;       /* if True - draw terrain features */
  int basemap_active;       // if True - draw (and request) the basemap
  MdvReader *terr;          // terrain heights, if configured
  MdvReader *basemap;       // basemap beneath all fields, if configured
};

class route_track_t {  // Route track
public:
  route_track_t() {
    num_segments = 0;
    total_length = 0.0;
    MEM_zero(x_pos);
    MEM_zero(y_pos);
    MEM_zero(x_world);
    MEM_zero(y_world);
    MEM_zero(lat);
    MEM_zero(lon);
    MEM_zero(seg_length);
    MEM_zero(navaid_id);
    MEM_zero(route_label);
  }
  int num_segments;
  double total_length; // Distance in KM of all segments
  int x_pos[Constants::MAX_ROUTE]; // pixel coords
  int y_pos[Constants::MAX_ROUTE];
  double x_world[Constants::MAX_ROUTE];   // proj coords
  double y_world[Constants::MAX_ROUTE];
  double lat[Constants::MAX_ROUTE];   // world coords
  double lon[Constants::MAX_ROUTE];
  double seg_length[Constants::MAX_ROUTE];
  char navaid_id[Constants::MAX_ROUTE][16];
  char route_label[64];
};

class prod_detail_thresh_t
{
public:
  prod_detail_thresh_t() {
    threshold = 0.0;
    adjustment = 0;
  }
  double threshold;
  int adjustment;
};

class prod_info_t
{
public:
  prod_info_t() {
    products_on = 0;
    prod_line_width = 0;
    prod_font_num = 0;    
    MEM_zero(detail);
  }
  int products_on;     /* Flag to turn products on/off globally */
  int prod_line_width; /* How wide to make the lines */
  int prod_font_num;    
  prod_detail_thresh_t detail[Constants::NUM_PRODUCT_DETAIL_THRESHOLDS];
};

class layers_t {

public:
  
  layers_t() {
    wind_vectors = 0;
    num_wind_sets = 0;
    MEM_zero(overlay_field_on);
    MEM_zero(overlay_field);
  }
  
  int wind_vectors;   /* Flag to turn on/off wind vectors as a whole */
  
  int overlay_field_on[Constants::NUM_GRID_LAYERS];  /* Flag to turn on overlaid grid */
  int overlay_field[Constants::NUM_GRID_LAYERS];  /* Which field to render */
  
  int num_wind_sets;    /* */
  
  vector<wind_data_t> wind; /* Pointer to Array of wind set info */
  
  earth_data_t earth; // Terrain and basemap data and info
  
};

// plan view window data

class win_param_t {

public:
  
  win_param_t()
  {
    zoom_level = 0;
    num_zoom_levels = 0;
    start_zoom_level = 0;
    origin_lat = 0.0;
    origin_lon = 0.0;
    min_x = max_x = 0.0;
    min_y = max_y = 0.0;
    cmin_x = cmax_x = 0.0;
    cmin_y = cmax_y = 0.0;
    km_across_screen = 0.0;
  }
  
  int zoom_level; /* index to use for zoom boundary coords */
  int num_zoom_levels; /* number of stored zoom levels */
  int start_zoom_level; /* The starting zoom level - for reset function */

  double origin_lat; /* Latitude origin of the window's coord system */
  double origin_lon; /* Longitude origin of the window's coord system */

  double min_x,max_x; /* Km limits of full display area */
  double min_y,max_y; /* Km limits of full display area */

  double cmin_x,cmax_x; /* X limits of current display area */
  double cmin_y,cmax_y; /* Y limits of current display area */

  double km_across_screen; /* Approx. distance across the window (KM) */

  route_track_t route;

  draw_dim_t img_dim; /* Image Pixmaps dimensions and positions */

};

///////////////////////////////////////////////////////////////////////
// map overlays

/* geographic feature Icon & label */

class Geo_feat_icondef_t {
public:
  Geo_feat_icondef_t() {
    num_points = 0;
    x = nullptr;
    y = nullptr;
    MEM_zero(name);
  }
  int num_points;
  short *x;
  short *y;
  char name[Constants::NAME_LENGTH];
};

class Geo_feat_label_t {
public:
  Geo_feat_label_t() {
    min_lat = 0.0;
    min_lon = 0.0;
    max_lat = 0.0;
    max_lon = 0.0;
    attach_lat = 0.0;
    attach_lon = 0.0;
    proj_x = 0.0;
    proj_y = 0.0;
    rotation = 0.0;
    MEM_zero(display_string);
  }
  double min_lat; /* latitude, longitude bounding box for text */
  double min_lon;
  double max_lat;
  double max_lon;
  double attach_lat;
  double attach_lon; /* latitude, longitude of the object associated with the label */
  double proj_x;
  double proj_y;
  double rotation; /* 0 = left to right, 90 = bottom to top, etc */
  char display_string[Constants::NAME_LENGTH]; /* String to display */
};

/* geographic feature Icon & label */

class Geo_feat_icon_t {
public:
  Geo_feat_icon_t() {
    lat = 0.0;
    lon = 0.0;
    proj_x = 0.0;
    proj_y = 0.0;
    text_x = 0;
    text_y = 0;
    MEM_zero(label);
    icon = nullptr;
  }
  double lat;
  double lon;
  double proj_x;
  double proj_y;
  short text_x;
  short text_y;
  char label[Constants::LABEL_LENGTH]; /* Label to display */
  Geo_feat_icondef_t *icon;
};

/* geographic feature lines */

class Geo_feat_polyline_t {
public:
  Geo_feat_polyline_t() {
    num_points = 0;
    min_x = 0.0;
    max_x = 0.0;
    min_y = 0.0;
    max_y = 0.0;
    lat = nullptr;
    lon = nullptr;
    proj_x = nullptr;
    proj_y = nullptr;
    MEM_zero(label);
  }
  int num_points;
  double min_x; /* Local coords bounding box */
  double max_x;
  double min_y;
  double max_y;
  double *lat;
  double *lon;
  double *proj_x;
  double *proj_y;
  char label[Constants::LABEL_LENGTH]; /* Label of polyline */
};

/* geographic feature coordinates & label */

class Geo_feat_coord_t {
public:
  Geo_feat_coord_t() {
    lab_pos = 0;
    lat = 0.0;
    lon = 0.0;
    MEM_zero(label);
  }
  int lab_pos; /* 1 = rt, 2 = top 3 = left, 4 = bot */
  double lat;
  double lon; /* latitude, longitude */
  char label[Constants::LABEL_LENGTH]; /* String to label coordinate with */
};

/* Arbitrary geographic coordinate */
class Geo_coord_t {
public:
  Geo_coord_t() {
    x = 0.0;
    y = 0.0;
  }
  double x;
  double y;
};
 
// main map overlay struct

class MapOverlay_t { /* Overlay data */

public:

  MapOverlay_t() {
    active = 0;
    default_on_state = 0;
    num_labels = 0;
    num_icons = 0;
    num_icondefs = 0;
    num_polylines = 0;
    num_alloc_labels = 0;
    num_alloc_icons = 0;
    num_alloc_icondefs = 0;
    num_alloc_polylines = 0;
    pixval = 0;
    line_width = 0;
    detail_thresh_min = 0;
    detail_thresh_max = 0;
    geo_label = NULL;
    geo_icon = NULL;
    geo_icondef = NULL;
    geo_polyline = NULL;
    mapParams = NULL;
  }
  
  long active; /* Current on/off state; 1 = active */
  long default_on_state; /* If set to 1, This map should appear by default */

  long num_labels; /* number of associated text strings in map overlay */
  long num_icons; /* number of icons in map overlay */
  long num_icondefs; /* number of icons in map overlay */
  long num_polylines; /* number of polylines in map overlay */

  long num_alloc_labels; /* number of allocated pointers for labels*/
  long num_alloc_icons; /* number of allocated pointers for number of icons */
  long num_alloc_icondefs; /* number of allocated pointers for number of icons */
  long num_alloc_polylines; /* number of allocated pointers for number of polylines */

  long pixval; /* X color cell value to use to draw in the proper color */
  long line_width; /* How wide to draw the line */

  double detail_thresh_min; /* Overlays are visible when distance (km) across */
  double detail_thresh_max; /* across the screen is between min and max */

  Geo_feat_label_t **geo_label;
  Geo_feat_icon_t **geo_icon;
  Geo_feat_icondef_t **geo_icondef;
  Geo_feat_polyline_t **geo_polyline;

  string map_file_name; /* Name of map file to read */
  string control_label; /* The overlay's GUI label */
  string map_name; /* Long ID */
  string map_code; /* SHORT NAME */
  string color_name; /* Current Color */

  Params::map_t *mapParams;

};

////////////////////////////////////////////////////////////
// GLOBAL DATA object - singleton

class GlobalData {
  
public:

  // destructor
  
  virtual ~GlobalData();
  
  // Retrieve the singleton instance of this class.
  
  static GlobalData &Instance() {
    if (_instance == nullptr) {
      _instance = new GlobalData;
    }
    return *_instance;
  }

  // Command line arguments
  
  int debug;        // Normal debugging flag  
  int debug1;       // More verbose debugging  flag 
  int debug2;       // Very verbose debug statements flag 

  string cacheDir;  // directory for storing cached temporary files
  string mapCacheDir;  // directory for storing cached map files
  string colorscaleCacheDir;  // directory for storing cached color scale files

  int display_projection;// Which projection CIDD Uses for display  - Enum

  int quiet_mode;   // 1 =  Do not output normal startup and shutdown messages
  int run_unmapped;   // 1 runs unmapped
  int use_cosine_correction; // use cosine correction for computing range in polar data

  int num_datafields;   // the number of fields in the data.info file 
  int num_map_overlays; // the number of overlays in the system 
  double aspect_correction; // Aspect ratio correction for LAT-LON mode 
  time_t epoch_start;      //  The start of the movie loop
  time_t epoch_end ;       //  the end of the movie loop

  // projections
  
  double proj_param[8];
  
  // Files, names, Commands and other text parameters
  const char *orig_wd;           // Original working directory
  const char *app_name;          // Application name 
  const char *app_instance;      // Application Instance 

  
  MdvxProj proj; // Display projection
  
  // X WINDOW Params

  win_param_t h_win;     // Plan view window parameters

  // Symbolic products - features
  
  prod_info_t prod;
  ProductMgr *prod_mgr;       // Products Manager
  WindManager *wind_mgr;      // Coordinates paired U/V wind requests

  // gridded data records
  
  MdvReader *mread[Constants::MAX_DATA_FIELDS];
  
  // Control variables for layers features
  
  layers_t layers;

  // map overlays
  
  vector<MapOverlay_t *> overlays;

  // shared memory

  int coord_key;
  coord_export_t *coord_expt; // Pointer to exported coordinates & info

private:
  
  // constructor - private so it cannot be called directly
  
  GlobalData();

  // instance

  static GlobalData *_instance;
  
};

#endif

