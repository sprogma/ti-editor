using System;
using System.Collections.Generic;
using System.Text;

namespace SharpGui.Abstractions;

public readonly record struct Size(float Width, float Height);

/// <summary>
/// Parent set size of child, without any feedbacks
/// </summary>
public interface ILayout
{
    void SetSize(Size finalSize);
}

/// <summary>
/// Constantly sized items
/// </summary>
public interface IFixedSizeLayout : ILayout
{
    Size GetConstantSize();
}

/// <summary>
/// Items with aspect ratio, etc. - allows to get second parameter by first
/// </summary>
public interface IDependentLayout : ILayout
{
    float MeasureHeight(float width);

    float MeasureWidth(float height);
}

/// <summary>
/// Flexible pane, from minsize to maxsize
/// </summary>
public interface IFlexibleLayout : ILayout
{
    (Size Min, Size Max) GetSizeBounds();
}

