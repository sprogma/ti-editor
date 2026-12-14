using SDL;

namespace SharpGui.Abstractions;

public interface ISimpleDrawer
{
    void Draw(SDL_GPUTexture destination, SDL_FRect destination_uv);
}