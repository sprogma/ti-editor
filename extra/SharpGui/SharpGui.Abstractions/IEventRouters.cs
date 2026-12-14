using System;
using System.Collections.Generic;
using System.Text;

namespace SharpGui.Abstractions;

public ref struct PointEventContext(SDL.SDL_Event rawEvent, SDL.SDL_FPoint localPosition)
{
    public readonly SDL.SDL_Event RawEvent = rawEvent;
    public SDL.SDL_FPoint LocalPosition = localPosition;
    public bool Handled = false;
}

/// <summary>
/// Single point input
/// </summary>
public interface IPointInput
{
    void Handle(ref PointEventContext context);
}

А ЧТО ДЕЛАТЬ С КЛАВИАТУРОЙ И ДРАГ (ПЕРЕТАСКИВАНИЕ ОКОШЕК)?