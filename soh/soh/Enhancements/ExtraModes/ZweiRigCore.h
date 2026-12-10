// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
#pragma once

// oot-z: Zwei's rig, the part with no game in it (so it can be checked on its own against the offline renders).
// His mesh skinned to Ganondorf's 25 limbs (with his own bone lengths), and his overcoat as one cape: a cloth of 36
// strands hung round his shoulders, the coat held a small gap off his body and moved by the cloth's sway, its arms
// carried by his arms, and lifted over his arms wherever they'd come through it.

namespace ZweiRig {

// A limb's matrix in the world (Ganondorf's model units to world units, his 0.01 scale in it): rows of [R | t]
struct Mat {
    float m[3][4];
};

// The cloth, from where it hangs on his chest (a new scene, a warp, a long gap)
void ClothReset(const Mat* limb, float yaw);
// One frame of the cloth. billow: how hard it billows (more running); phaseStep: how fast its waves travel; minY:
// the floor, in the skeleton's own space
void ClothStep(const Mat* limb, float yaw, float billow, float phaseStep, float minY);
// Every corner of his mesh (three per face, ZweiRigData::kFaces of them), where it's drawn this frame, in the
// skeleton's space (before he's set on the floor and shrunk to his height)
void Deform(const Mat* limb, float yaw, float (*out)[3]);
// How much thicker his thighs and shins are drawn than modelled (1: as modelled; the user found them spindly)
void SetLegGirth(float g);

// The coat's yoke left on his body (his model has nothing under the coat's upper back): how many faces, which coat
// face each copies (for its colour), and where its corners are this frame (his skin alone, as the coat sits at rest;
// after Deform)
int ShellFaces();
int ShellFace(int i);
void ShellTri(int i, float out[3][3]);

// The baked tables the game side draws and poses him with
struct Tables {
    int faces;
    const unsigned char* faceRGB;      // (three a face)
    const unsigned char* faceTextured; // (his face: drawn with the atlas)
    const float* cornerUV;             // (two a corner, 0..1 across the atlas)
    int atlas;                         // (its width and height)
    const unsigned char* atlasRGBA32;
    const float* limbPos;              // (25 x 3: each limb's place on its parent, his bone lengths)
    const unsigned char* limbPosSet;
    const short* ownJoints;            // (26 x 3: his own idle, root translation first)
    const float* meanWalk;             // (pelvis, chest, head-on-chest: 3 x 3 x 3, row by row)
    const float* meanSprint;
    const float* toeDir;               // (left foot, right foot: his toes in each foot's own space)
    float restHeight;                  // (his height at Ganondorf's size)
    float zu;                          // (world units at Ganondorf's size a unit of Zwei's model)
    // probe points for his props (see Probe): his mouth (cigA) and points 0.01 of his model along his head's x, y
    // and z from it (cigX, cigY, cigB); hands (wrist, fingertips); holsters (top,
    // bottom, a point ahead of the top)
    int cigA, cigB, cigX, cigY, lWr, lTip, rWr, rTip, lHolA, lHolB, lHolF, rHolA, rHolB, rHolF;
};
// A probe point (a point of his model carried by a limb) in the world
void Probe(const Mat* limb, int probe, float out[3]);
const Tables& GetTables();

// The cloth's joints (kStrands x kJoints x 3), for the check
const float* ClothJoints();
void SetClothJoints(const float* p);

} // namespace ZweiRig
