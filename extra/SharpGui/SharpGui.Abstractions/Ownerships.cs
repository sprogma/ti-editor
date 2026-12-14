using System;
using System.Collections.Generic;
using System.Text;

namespace SharpGui.Abstractions;

/// <summary>
/// Base contract for any pane
/// </summary>
public interface IOwner
{
    /// <summary>
    /// all direct child panes owned by this node.
    /// </summary>
    IEnumerable<IPane> Children { get; }
}

/// <summary>
/// holds at most one child pane
/// </summary>
public interface ISingleOwner : IOwner
{
    /// <summary>
    /// Gets the single child pane, or null if empty.
    /// </summary>
    IPane? Child { get; }

    IEnumerable<IPane> IOwner.Children => Child is not null ? [Child] : [];
}

/// <summary>
/// collection of child panes
/// </summary>
public interface IMultiOwner : IOwner
{
    /// <summary>
    /// Gets an indexed list of child panes.
    /// </summary>
    new IReadOnlyList<IPane> Children { get; }

    IEnumerable<IPane> IOwner.Children => Children;
}

/// <summary>
/// 2D grid pane, supporting coordinate-based child lookup.
/// </summary>
public interface ITableOwner : IOwner
{
    int Columns { get; }
    int Rows { get; }

    /// <summary>
    /// Get given child
    /// </summary>
    IPane? ChildAt(int column, int row);
}
/// <summary>
/// Mutable container with single child pane.
/// </summary>
public interface ISingleContainer : ISingleOwner
{
    /// <summary>
    /// sets the single child pane.
    /// </summary>
    void SetChild(IPane? child);
}

/// <summary>
/// Mutable container with ordered list of child panes.
/// </summary>
public interface IMultiContainer : IMultiOwner
{
    void Add(IPane child);
    void Insert(int index, IPane child);
    bool Remove(IPane child);
    void Clear();
}

/// <summary>
/// Mutable container managing child panes in a grid.
/// </summary>
public interface ITableContainer : ITableOwner
{
    void SetChild(IPane? child, int column, int row);
}
