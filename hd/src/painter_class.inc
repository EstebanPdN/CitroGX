// The class of both painters; see painter.hpp.
class WW_PAINTER {
public:
    static constexpr bool kHd = WW_PAINTER_HD;
    bool faceCulling_{true}, softIndoors_{true};
#if WW_PAINTER_HD
    void releaseMaps();
#endif
    explicit WW_PAINTER(const Fixed& fixed) : fixed_(fixed), made_(kMade), state_(kMade), faces_(fixed.sun ? kFaceCount : 0) {}
    // `halfway`: the moment between the last step and this one, instead of this one. `first`: the step's first picture.
    Count paint(const Record& record, bool halfway, bool first, Words& out, float previous = .5f);
    // Both pictures of a step from one walk over its entries: the lists differ in little more than matrices. A mesh is in
    // both if either picture shows it.
    void paintBoth(const Record& record, Words& halfway, Words& now, Count (&counts)[2], unsigned firstPart = 0);
    static constexpr unsigned kNotes = 2048;
    VideoMemory& video() { return video_; }
#ifdef CITROGX_HD_CHECK_PAIRS
    // Again: the images and meshes stay where they are. Everything: nothing is left out for being outside, either.
    enum class Check : u8 { None, Again, Everything } check{};
#endif
    const Entry** notes{};           // For render::costs(): the entry that each drawing comes from
    PainterTrace trace{};

private:
    static constexpr unsigned kMade = 2048; // Matrices kept in front of an eye; more are made again for each use
    struct Front { Matrix m[2]; };   // In each of the two moments; if they are the same, only the first is there
    enum State : u8 { Made = 1, Odd = 2, Differs = 4 }; // Odd: no good for normals

    void walk(const Record& record);
    void start();
    void forget();
    // The second list gets what was written to the first since the last time. Before and after words of its own.
    void sync() {
        if (!other_) return;
        other_->copy(w_->data() + synced_, w_->size() - synced_);
        synced_ = w_->size();
    }
    void synced() { synced_ = w_->size(); }
    void target(const device::Target& t);
    void eye(const Eye& e);
    void window(float x, float y, float width, float height);
    void clip(const ScissorEntry& e);
    const Entry* silhouette(const SilhouetteEntry& e);
    const Entry* copy(const CopyEntry& e, bool consecutive);
    void empty(u32 rgba);
    bool drawCopy(unsigned copy);
    bool shinesThrough(const Surface& s) const;
    void surface(const Surface& s, const float* step, bool byHand); // step: of coordinates 0 and 1
    void coordinatesByHand(const Surface& s, const float* step);
    void fog(const Surface& s, float* row, unsigned moment) const;
    void mixFog(const Surface& s, const native::Look& look, u8* v, bool lit);
    const native::Image& imageOf(const Surface& s, unsigned unit, bool ramp) const;
    void endList(unsigned copy);
    void endOne(unsigned which, unsigned copy, const ReadEntry* read = nullptr);
    void measured(const Surface& s, const Pose& pose, unsigned joint, const float* origin);
    void switches(bool uneven);
    void motion(bool own);           // Whether the vertices have movements of their own
    void image(unsigned unit, const native::Image& image, unsigned kind, int detail = 0); // 0 flat, 2 shadows, 3 divided
    void vertices(u32 at, u32 flags, unsigned stride, const void* normals = nullptr);
    struct MeshPlace { u32 vertices, indices; };
    MeshPlace placeOf(const native::Shape& s, const u8* base);
    void constants(u32 slots);
    void pixels(const Surface& s);
    Matrix inWorld(const Pose& pose, unsigned number, unsigned moment) const;
    const Front* inFront(const Pose& pose, unsigned number, Front& spare, u8& state); // Adds to the state
    void palette(const Front* const* m, unsigned count, bool differs);
    void indexed(u32 at, u32 count, bool strip);
    void arrays(unsigned primitive, u32 count);
    void mesh(const MeshEntry& e);
    void copies(const MeshEntry& e);
    void batch(const BatchEntry& e);
    void mist(const BatchEntry& e);
    void mistQuad(const Surface& s, const Vertex* from = nullptr, unsigned count = 1); // One over the whole target, or these
    void into(const device::Target& t, const Surface& s); // The whole of it, with its own small coordinates
    void brighten(const BrightenEntry& e);
    // A look as the HD mode draws it, and which image and matrix of the surface each unit takes.
    struct Noted {
        native::Look look;
        u8 from[3], at, dim;
        u8 dark, mix;                // The first of the three values that are its shadow colour; the stage that mixes it in
        bool inVertex, sun, holes, share;
        bool room;                   // roomLight()
        bool weaker;                 // In the shade it has a part of its own light
        bool lava;                   // Its painted light glows by itself where the red says so
        bool fewer;                  // Some of the light's colours are darker than the shade: what is left is P_Bright
        u8 hue;                      // The unit that has the sunlit hue of each corner; 0: none
    };
    bool noteLight(const Surface& s, Noted& n) const;
    static bool lightInside(Noted& n, unsigned at, int first);
    bool roomLight(const Surface& s, Noted& n) const;
    bool rimLight(Noted& n) const;
    bool lavaLight(Noted& n) const;
    // Its colours, and its strengths in w: with the turn upwards, towards the sun, of ground, and those for the gain.
    struct RoomLight { float upright[4], up[4], sun[3], ground, even[3], least, left[3]; };
    u32 meanOf(const Surface& s) const;
    void toeOf(const Surface& s);
    float toe_[3]{};                 // How much too bright a dark image comes out: toeOf()
    // A colour in the shade, of 255, and in the sun: what it is under an overcast sky. Mixed as light.
    u8 lessShade(u8 shade, float lit) const { return hd_.cover > 0 && lit > shade ? u8(std::min(std::sqrt(shade * shade + hd_.cover * (lit * lit - shade * shade)), 255.f) + .5f) : shade; }
    float less(unsigned c, float light) const { return std::max(light - toe_[c] * (1 - light), .3f * light); }
    RoomLight roomColours(const u8* dark, const u8* sun, float gain, float whole) const; // hue_ is the painted light's
    float towards(const Matrix& view, unsigned c) const; // The way to the sun, in front of the eye
    bool roundLight(Noted& n) const;
    bool edgeLight(Noted& n) const;
    // ---- The sun (sunlight.cpp)
    // From Slope on the first four again and again, for faces that the light runs along: with each of shadow::slopeStep
    enum class SunSource : u8 { Fine, Middle, Wide, Far, Unlit, Close, Slope };
    static constexpr unsigned kSunLevels = 4;
    static_assert(unsigned(SunSource::Slope) + shadow::kSlopes * kSunLevels == shadow::kSources);
    static constexpr bool isSlope(SunSource s) { return s >= SunSource::Slope; }
    static constexpr unsigned slopeOf(SunSource s) { return (unsigned(s) - unsigned(SunSource::Slope)) / kSunLevels; }
    static constexpr SunSource asUsual(SunSource s) { return isSlope(s) ? SunSource((unsigned(s) - unsigned(SunSource::Slope)) % kSunLevels) : s; }
    static constexpr SunSource onSlope(SunSource s, unsigned n) { return s < SunSource::Unlit ? SunSource(unsigned(SunSource::Slope) + n * kSunLevels + unsigned(s)) : s; }
    // What a room reads first: a map as large as the room, or as what is near in a large one. Its light comes from nearby,
    // and the shadows in it have soft edges, as on the Wii U (soften()). The finest is only kept for the persons' own.
    SunSource finest() const { return hd_.walled ? SunSource::Middle : SunSource::Fine; }
    using SunWindows = shadow::Windows<SunSource>;
    class Casters;
    void sunlight(const Record& record);
    void closeSun(const Record& record);
    bool layMaps();
    void keepMaps(const Record& record, const Casters& casters);
    void stir(const Record& record, const Casters& casters);
    void carry(u8* to, unsigned low);
    void toScreen();
    bool piece(const shadow::Map& m, unsigned n, const Record& record, const Casters& casters);
    void soften();
    void softenNot();
    void softenNext();
    bool overRoom(const Record& record, Casters casters, shadow::Map& m, float (&center)[3]) const;
    void exchange();
    bool castStill(const Record& record, Casters casters);
    const Pose& resting(const MeshEntry& e, Pose& spare);
    void sunWindow(const device::Target& t, const u32 (&from)[2], const u32 (&to)[2]);
    void sunScissor(const u32 (&from)[2], const u32 (&to)[2]);
    bool isClose(const MeshEntry& e) const; // Wholly in the map around a person
#if WW_PAINTER_HD
    void windowsOf(const Matrix& world, const float* origin, SunWindows& w) const;
    const shadow::Map& mapOf(SunSource source) const;
#else                                // Never called; a build for training does not find that out by itself
    void windowsOf(const Matrix&, const float*, SunWindows&) const {}
    const shadow::Map& mapOf(SunSource) const { return maps_[0]; }
#endif
    SunSource sourceOf(const Matrix& at, float around) const;
    const native::Image& shadeOf(SunSource source) const;
    void sunFrom(SunSource source);  // What is drawn next with this surface reads that map
    void sunRows(const shadow::Map& m);
    struct Step { float at0, end, nearer; };
    Step sunward(const shadow::Map& m) const;
    bool batchByMap(const BatchEntry& e, u32* rest = nullptr); // `rest`: how many corners lie in no map, last in what it grouped
    static bool waterLight(const Surface& s, Noted& n);
    void drawPieces(const native::Shape& s);
    bool beam(const native::Shape& s, const u8* base, const Matrix& front);
    void caster(const Surface& s, const float* step);
    void lamps(const MeshEntry& e);
    bool full(const MeshEntry& e) const;
    void inTwo(const MeshEntry& e);
    static bool isBody(const Surface& s); // A body of light
    void body(const MeshEntry& e);
    void lampLight(const Surface& s, const float* step);
    bool dark(const Matrix& m, const float* center, const float* extent, unsigned eye=0) const;
    void sendProjection();
    void uniforms(unsigned first, unsigned count, const float (*values)[4], const float (*others)[4] = nullptr);
    bool outside(const float (&planes)[6][4], const float* center, const float* extent) const;
    void set(unsigned r, u32 value, u32& kept, unsigned mask = 15) {
        if (kept == value) return;
        kept = value;
        w_->one(r, value, mask);
    }

    const Fixed& fixed_;
    VideoMemory video_;
    shadow::IndexPool grouped_;
    Words *w_{}, *other_{};          // The other list: of the step itself, while w_ is of the moment before it
    std::size_t synced_{};
    Count count_{}, otherCount_{};
    bool halfway_{}, first_{};
    WW_HD_ONLY(u8) hdCode_{};                    // Of fixed_.hdProgram, from 1; 0: program
    float previous_[2]{};            // Fraction of the preceding rendered pose in each list

    // The eye of the entries that follow, in each list's moment.
    struct Moment {
        float projection[4][4]{};    // Upright, for the test of what is outside
        Frustum frustum;
        Matrix view{};               // From the world to in front of the eye, in this picture
        Matrix back{};               // The other way
        Matrix half{};               // From in front of the eye at the step to in front of it in this picture
        bool moving{};               // This picture lies between two steps
        float previous{};
        float vertexPart{};          // Of the movement of vertices that have their own
    } moment_[2];
    void moment(Moment& m, const Eye& e, float previous);
    const Veil* const* veils_{};     // Of the record
    bool veiled_{};                  // The eye of the entries that follow is the one they were made for
    // Whether the scenery hides a box in every picture of the step. now, before: from its own places to the world.
    struct Behind2 { Matrix now, before; };
    bool behind(const Matrix& now, const Matrix& before, Behind2& b) const;
    bool hidden(const Behind2& b, const float* center, const float* extent) const;
    bool loud_{};                    // Only what the scenery hides is drawn, in a colour of its own: a test (gHdTry 253)
    unsigned moments_{1};            // 2: what the eye shows differs between the lists
    bool sameProjection_{};
    float window_[4]{};              // Left, top, width, height
    // Where the small image being drawn into starts, from the lowest row of its target; below 0: the picture itself.
    int cellX_{-1}, cellY_{};
    float pictureWindow_[4]{};       // The picture's window and scissor, for when it goes on
    ScissorEntry scissor_{}, pictureScissor_{};
    // What part of the screen the coordinates 0 to 1 of a copy of the picture cover: u = u0 + u1 t, v = v0 + v1 s (the
    // copy lies on its side); and the last places in it that hold a picture. Copies outlive the picture they show.
    struct Cover { float u0, u1, v0, v1, uEnd, vEnd, width, height; };
    Cover covers_[device::kCopies]{};
    u32 *listStart_{}, *otherStart_{};

    // Matrices of poses in front of this eye, made when they are first used.
    std::vector<Front> made_;
    std::vector<u8> state_;          // Of each; 0: not made
    u32 stamp_{};                    // Counts eyes; a pose that has it has its place in made_
    u32 used_{};

    // The surface that the registers hold, and what is left to do for each mesh with it.
#if WW_PAINTER_HD
    Hd hd_{};
#else
    [[no_unique_address]] NoHd hd_{};
#endif
    const Surface* last_{};
    float lastStep_[2]{};
    bool plain_{};                   // hand.v.pica draws it
    enum class Half : u8 { None, Images, Light } half_{}; // Which half of a mesh is drawn: inTwo()
    WW_HD_ONLY(bool) picked_{};                  // The vertex colour's alpha notes the light (HD mode)
    u32 switches_{};                 // Of the vertex program
    bool blendWindow_{};
    u8 seen_ = 255;                  // Of what is drawn (Pose::seen)
    u32 blendHeld_{};                // The blending unit's constant
    WW_HD_ONLY(bool) plantPass_{}, water_{}; // water_: the part of the sea that lies in a map of the sun
    bool actor_{};                   // No scenery: only that throws shadows on it
    float near_[2][2]{};             // The part of the sun's image, -1 to 1, where the shadows of plants are looked for
    WW_HD_ONLY(bool) casting_{};                 // The sun's picture is being drawn
    WW_HD_ONLY(u8) left_{};                      // The light that what is drawn into it leaves: 0 none, a solid thing
    WW_HD_ONLY(const Hd::Lamp*) lamp_{};         // Its light is laid over a mesh that was just drawn
    struct LampView {
        float center[2][3]{};
        LampWindow bounds{};
    } lampView_[Hd::kLamps];
    unsigned lampStamp_{};
    WW_HD_ONLY(bool) lampUnits_{};
    float lampPlace_[2][3]{};        // In front of the eye, in each moment
    float lampFacing_{};             // What its light is multiplied by before it ends at 1
    // The maps of the sun, the finest first, and where their successors are drawn.
    shadow::Map maps_[kSunLevels + 1], *level_[kSunLevels]{}, *spare_{}, close_{};
    native::Image mapImage_[kSunLevels + 1]{}, stirImage_[kSunLevels + 1]{}, stillImage_[kSunLevels]{}, scratchImage_{}, closeImage_{};
    struct { shadow::Map* map; unsigned level, next; } bake_{};
#if WW_PAINTER_HD
    struct { shadow::Map* map; unsigned steps; } soft_{}; // Whose edges become soft; the steps since it was drawn
#endif
    bool laid_{};
    unsigned scenery_{}, waited_{};  // The place; steps since then without a map
    float before_[3]{}, pace_[3]{};
    shadow::RestingPoses resting_;
    std::vector<Matrix> rows_;
    std::vector<u8> rowSource_;
    shadow::Splitter splitter_;
    Pieces pieces_;
    unsigned faceBudget_{}, mapStamp_{};
    const shadow::Map* stirOf_{};    // The map whose second picture lies in the GPU's own memory
    u32 hue_{}, lastHue_{};          // Pose::hues of this shape, three bytes; 0: none
    u8 floor_{255}, lastFloor_{255}; // Its fourth: how much of the shape is ground
    bool painted_{}, lastPainted_{}; // Its colours are painted light: Pose::painted
    WW_HD_ONLY(bool) solid_{}, lastSolid_{};     // ShapeSolid
    WW_HD_ONLY(bool) bare_{}, lastBare_{}, roomy_{}; // The next mesh has no normals at all; the surface is a roomLight() one
    enum class Shine : u8 { Keep, Clear, Set, Strong, Person };
    WW_HD_ONLY(Shine) shine_{}; // What becomes of the mark of what shines by itself
    WW_HD_ONLY(bool) shone_{};                   // Something but the sky has it
    WW_HD_ONLY(bool) scene_{};                   // From the start of a picture to brighten(): what is drawn may shine
    WW_HD_ONLY(bool) light_{}, lit_{}, unlit_{}, sheet_{}, strong_{}; // ShapeShines, ShapeLit, ShapeUnlit, ShapeWater
    WW_HD_ONLY(bool) marking_{};                 // Drawn once more, for its mark alone
    WW_HD_ONLY(bool) sunny_{}, sunlit_{}, canCullFaces_{}, closing_{}, isClose_{};
    WW_HD_ONLY(float) further_{1};   // To the ground behind what is drawn raised over it (Behind)
    float ground_[3]{};              // The way that ground looks, in front of the eye
    WW_HD_ONLY(bool) stands_{}, lastStands_{};     // What is drawn never moves; of what the registers hold
    WW_HD_ONLY(bool) stirs_{}, sunStirs_{};        // It shows the shadows of what moves, too
    WW_HD_ONLY(bool) back_{};                      // Of what is drawn for the sun the far sides count (caster)
    // Persons and things show those of the scenery, and near the player each its own (close_). A boss is so large that its own
    // are seen from far away, and large enough beside a pixel of the maps to show them without stripes.
    static constexpr unsigned kBroads = 8;
    static constexpr float kBroad = 500;           // Half of its size, with 150 round its joints
    const Pose* broad_[kBroads];
    unsigned broads_{};
    bool isBroad(const Pose& p) const {
        for (unsigned i = 0; i < broads_; ++i) if (broad_[i] == &p) return true;
        return false;
    }
    float broadest_{};                             // The largest one's size, 0: there is none
    float broadFrom_[2]{}, broadTo_[2]{};          // Where they are, as the light sees them (stationaryGrid)
    WW_HD_ONLY(SunSource) sunSource_{SunSource::Fine}, sunPick_{SunSource::Fine}; // Of what the registers hold; of the next surface
    // Static room geometry shares its light-facing classification across
    // both pictures and all views of the same shadow projection.
    // Closely spaced static clusters can hash to the same slot. A
    // short probe avoids reclassifying thousands of triangles every step.
    static constexpr unsigned kFaceCount=1024;
    struct FaceMask {
        const void* normals{};      // Those that it was worked out with: they come later than the shape
        const u16* indices{};
        Matrix world{};
        static constexpr unsigned words=(native::kClusterTriangles+31)/32;
        u32 bits[words]{}, slope[2][words]{};    // Not lit; one more than which slope, 0 as usual
        float way[3]{};              // Of the light that the bits are for
        unsigned size{};
        bool any{};                  // Of the two above
        float eye[3]{};
        u32 hidden[words]{};
        bool checked{}, someHidden{};
        shadow::Reach reach;
        shadow::Reach::Box box[native::kClusterTriangles]; // Of each triangle
    };
    std::vector<FaceMask> faces_;
    std::vector<skin::Cache> jointBoxes_;
    WW_HD_ONLY(bool) checkJoints_{};
    struct Unit { u8 rows; bool normal; float size[3]; u8 from; };
    Unit measured_[3]{};             // Units whose coordinates start from places or normals; rows 0: does not
    bool measures_{};

    // Registers as they were last written; a value no register takes stands for "unknown".
    static constexpr u32 kUnknown = 0xDEADBEEF;
    u32 uniformMask_{};
    float uniforms_[32][4]{};        // Projection to around, after the joint palette
    u32 otherMask_{};                // Rows that the other list holds with values of its own
    float otherUniforms_[32][4]{};
    u32 stage_[6][5]{};
    unsigned activeStages_{6};       // An unknown TEV stage must be explicitly cleared.
    Front rigid_{};
    unsigned rigidViews_{};          // 0 unknown, 1 shared, 2 interpolated
    u32 unit_[3][6]{};
    bool newImage_{};                // A unit got another one
    u32 units_{}, bools_{}, buffer_{}, bufferColor_{}, format_{}, entry_{};
    u32 alphaTest_{}, operation_{}, blend_{}, logic_{}, depth_{}, cull_{}, marks_{}, markOperation_{};
    u32 access_{}, early_{};
    int motion_{};
    bool ownMotion_{};
    float fogBend_{}, fogStretch_{1}, fogRow_{.5f}, fogFar_{1e9f}; // The HD mode's fog; how far away the next shape ends
    unsigned fogHue_{};
};
