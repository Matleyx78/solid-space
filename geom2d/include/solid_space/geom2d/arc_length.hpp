// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Contract with Tecnigrafo (ADR 0007, point 15): see ADR 0020, request #327.
//
// Lengths, points at a distance along the curve and areas of the ellipse
// (ellipse.hpp) and of the spline (spline.hpp). They are constructions: each
// value is rounded within the error declared here, and nothing below is a
// decision but the checks of the data. The rule at the top of curves.hpp on
// data of magnitude below 2^-50 holds here too. The data are checked as
// ellipse.hpp and spline.hpp say; a distance given with a curve is checked
// after it (input 1): invalidValue when it is NaN or infinite.

#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "solid_space/geom2d/spline.hpp"

#include <cstdint>

namespace solid_space::geom2d {

/// Largest error of a length or of a distance along an ellipse or a spline,
/// relative: a returned length differs from the exact length L by at most
/// kRelativeLengthError * max(M, L), with M the magnitude of the curve.
/// 2^-40 is about 9.1e-13: far below the four decimals of the Current length
/// of AutoCAD for every drawing in the domain, and far above the rounding of
/// a double, so that a numerical integration can guarantee it.
inline constexpr double kRelativeLengthError = 0x1p-40;

/// Largest error of an area, relative to the square of the magnitude: a
/// returned area differs from the exact area A by at most
/// kRelativeAreaError * M * M. 2^-40 as for lengths.
inline constexpr double kRelativeAreaError = 0x1p-40;

/// The arc length of an ellipse or of an elliptical arc as given (never its
/// extension), within kRelativeLengthError.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve (input 0).
[[nodiscard]] Result<double> length(const Ellipse& ellipse);

/// The arc length of a spline as given (never its extension), within
/// kRelativeLengthError. A closed spline is measured once around.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve (input 0).
[[nodiscard]] Result<double> length(const Spline& spline);

/// From which end a distance along a curve is measured.
enum class MeasuredFrom : std::uint8_t {
    /// From the start, in the direction of the curve.
    start,
    /// From the end, against the direction of the curve.
    end,
};

/// A point at a distance along an ellipse.
struct EllipseStation {
    /// Within kRelativePointError (curves.hpp) of the exact point at the
    /// exact distance d', where d' is the given distance moved by at most
    /// kRelativeLengthError * max(M, |distance|).
    Point2 point;
    /// The parameter of that exact point in the sense of Ellipse (the point
    /// F(cos t, sin t)), in [0, kFullTurn), within kRelativeLengthError
    /// radians of it: the new startParameter or endParameter that LENGTHEN
    /// writes.
    double parameter = 0.0;
    /// Where the exact point lies on the ellipse as given, as in
    /// ellipse.hpp: afterEnd for a point of the carrying ellipse outside an
    /// elliptical arc. Within kRelativeLengthError * max(M, |distance|) of an
    /// end along the curve, the choice between the end and the location next
    /// to it is free (the band of ADR 0013, point 4).
    Location location = Location::inside;
};

/// The point at a given distance along an ellipse or an elliptical arc,
/// measured from one of its ends: LENGTHEN, which moves the end of an arc
/// along its ellipse, and the snap Midpoint (distance length / 2). A positive
/// distance goes into the curve (from the start counterclockwise, from the end
/// clockwise); a negative one goes out of it, along the carrying ellipse, as
/// when LENGTHEN makes an arc longer. On a whole ellipse the start is the
/// point in direction D0 (see Ellipse). A distance longer than the carrying
/// ellipse goes around it again: deciding whether the new arc overlaps itself
/// is left to the caller, with length().
///
/// A whole turn (#341, an input outside any real use: docs/CONTRATTI.md,
/// "Buchi visibili e no"). The caller compares the length of the new arc (the
/// total distance it asks for) with length() of the whole carrying ellipse.
/// Within kRelativeLengthError * max(M, L) of the exact length L of the
/// carrying ellipse, whether the new arc reaches a whole turn is free (band):
/// a reference case does not impose either answer there. The parameter, in
/// [0, kFullTurn), never tells how many turns were made.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the ellipse
/// (input 0); invalidValue for a distance that is NaN or infinite, outOfDomain
/// for one of magnitude beyond robust::kMaxCoordinate (input 1).
[[nodiscard]] Result<EllipseStation> pointAtDistance(const Ellipse& ellipse, MeasuredFrom from,
                                                     double distance);

/// A point at a distance along a spline.
struct SplineStation {
    /// Within kRelativePointError (curves.hpp) of the exact point at the
    /// exact distance d', where d' is the given distance moved by at most
    /// kRelativeLengthError * max(M, |distance|).
    Point2 point;
    /// Its position: parameter within the same bound (pointAt(parameter) is
    /// within kRelativePointError of the exact point, or as SplinePosition
    /// says when the doubles of the parameter cannot hold the point, #337).
    /// atStart or atEnd only for a distance of exactly zero or exactly the
    /// length that length() returns, with point equal to the end of
    /// endpoints(), bit for bit; on a closed spline the end is atStart with
    /// parameter u_p (SplinePosition).
    SplinePosition position;
};

/// The point at a given distance along a spline as given, from one of its
/// ends: the snap Midpoint (distance length / 2, which on a closed spline is
/// measured from its start), LENGTHEN Total on a spline, which only makes it
/// shorter (ADR 0060 of Tecnigrafo, point 6), and the other points that a
/// command places along the curve. The distance runs from 0 to the length that
/// length() returns, both included; a spline is never measured beyond its
/// ends (the prolongation of EXTEND is part() in spline.hpp).
///
/// The limit of the distance is the double that length() returns for the
/// same spline (the same bits everywhere, ADR 0008, point 5), not the exact
/// length L (#340, docs/CONTRATTI.md, "Buchi visibili e no"): a distance
/// between L and that double, within kRelativeLengthError * max(M, L) of L,
/// may give outOfDomain or the end (band), and a reference case does not
/// impose either; a distance equal to the double that length() returns
/// always gives the other end, with its location (atStart or atEnd).
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue for a distance that is NaN or infinite, outOfDomain
/// for one below zero or above the length that length() returns (input 1).
[[nodiscard]] Result<SplineStation> pointAtDistance(const Spline& spline, MeasuredFrom from,
                                                    double distance);

/// The area enclosed by an ellipse, within kRelativeAreaError: pi times the
/// two semi-axes for a whole ellipse. For an elliptical arc, the area between
/// the arc and the chord that joins its ends.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve (input 0).
[[nodiscard]] Result<double> area(const Ellipse& ellipse);

/// The area enclosed by a spline, within kRelativeAreaError: for a closed
/// spline the region it bounds, for an open one the region bounded by the
/// curve and the chord from its end back to its start. It is the absolute
/// value of the signed area (the integral of (x dy - y dx) / 2 around the
/// loop), so a loop that crosses itself counts its lobes with their signs.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve (input 0).
[[nodiscard]] Result<double> area(const Spline& spline);

}  // namespace solid_space::geom2d
