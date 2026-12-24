// AssetPayloads.cpp — ver AssetPayloads.h.
#include "Assets/AssetPayloads.h"

#include <algorithm>

#include "Serialization/MemoryArchive.h"
#include "String/Text.h"

namespace Faro
{
    namespace
    {
        constexpr uint32 MaxTextureSize = 16384; // límite de Direct3D 11

        void WriteGuid(FMemoryWriter& Writer, const FGuid& Id) { Writer.WriteBytes(Id.Bytes.data(), Id.Bytes.size()); }

        [[nodiscard]] FGuid ReadGuid(FMemoryReader& Reader)
        {
            FGuid Id;
            Reader.ReadBytes(Id.Bytes.data(), Id.Bytes.size());
            return Id;
        }

        // Listas de datos planos: recuento + bytes. El recuento se compara con lo que queda antes de
        // reservar memoria, para que un archivo dañado no pida gigas.
        template <typename TList>
        void WriteList(FMemoryWriter& Writer, const TList& List)
        {
            Writer.WriteValue(static_cast<uint32>(List.size()));
            Writer.WriteBytes(List.data(), List.size() * sizeof(*List.data()));
        }

        template <typename TList>
        void ReadList(FMemoryReader& Reader, TList& List)
        {
            using TItem = std::remove_cvref_t<decltype(*List.data())>;
            static_assert(std::is_trivially_copyable_v<TItem>);
            const uint32 Count = Reader.ReadValue<uint32>();
            if (Count > Reader.Remaining() / sizeof(TItem))
            {
                Reader.Skip(Reader.Remaining() + 1); // marca el error
                return;
            }
            List.resize(Count);
            if (Count > 0)
            {
                Reader.ReadBytes(List.data(), Count * sizeof(TItem));
            }
        }

        void WriteColor(FMemoryWriter& Writer, const FLinearColor& Color)
        {
            for (const float Value : {Color.R, Color.G, Color.B, Color.A})
            {
                Writer.WriteValue(Value);
            }
        }

        [[nodiscard]] FLinearColor ReadColor(FMemoryReader& Reader)
        {
            FLinearColor Color;
            for (float* const Value : {&Color.R, &Color.G, &Color.B, &Color.A})
            {
                *Value = Reader.ReadValue<float>();
            }
            return Color;
        }

        // Sobrar bytes es tan sospechoso como que falten: el tipo no es el que dice la cabecera.
        bool Finish(const FMemoryReader& Reader, FString& OutError)
        {
            if (Reader.HasError() || Reader.Remaining() != 0)
            {
                OutError = FARO_TEXT("Assets", "DatosAsset", "los datos del asset están incompletos o dañados.").ToString();
                return false;
            }
            return true;
        }
    }

    std::vector<uint8> WriteMeshPayload(const FStaticMeshAssetData& Data)
    {
        FMemoryWriter Writer;
        Writer.WriteString(Data.Mesh.Name.View());
        WriteList(Writer, Data.Mesh.Vertices);
        WriteList(Writer, Data.Mesh.Indices);
        WriteList(Writer, Data.Mesh.Sections);
        Writer.WriteValue(static_cast<uint32>(Data.Mesh.Materials.size()));
        for (size_t Slot = 0; Slot < Data.Mesh.Materials.size(); ++Slot)
        {
            Writer.WriteString(Data.Mesh.Materials[Slot].Name.View());
            WriteGuid(Writer, Slot < Data.Materials.size() ? Data.Materials[Slot] : FGuid{});
        }
        return Writer.TakeBuffer();
    }

    bool ReadMeshPayload(std::span<const uint8> Bytes, FStaticMeshAssetData& Out, FString& OutError)
    {
        FMemoryReader Reader(Bytes);
        FStaticMeshAssetData Result;
        Result.Mesh.Name = Reader.ReadString();
        ReadList(Reader, Result.Mesh.Vertices);
        ReadList(Reader, Result.Mesh.Indices);
        ReadList(Reader, Result.Mesh.Sections);
        const uint32 SlotCount = Reader.ReadValue<uint32>();
        for (uint32 Slot = 0; Slot < SlotCount && !Reader.HasError(); ++Slot)
        {
            Renderer::FMeshMaterialDesc Desc;
            Desc.Name = Reader.ReadString();
            Result.Mesh.Materials.push_back(std::move(Desc));
            Result.Materials.push_back(ReadGuid(Reader));
        }
        if (!Finish(Reader, OutError) || !Result.Mesh.Validate(OutError))
        {
            return false;
        }
        Result.Mesh.ComputeBounds();
        Out = std::move(Result);
        return true;
    }

    std::vector<uint8> WriteMaterialPayload(const FMaterialAssetData& Data)
    {
        FMemoryWriter Writer;
        Writer.WriteString(Data.Desc.Name.View());
        WriteColor(Writer, Data.Desc.BaseColor);
        WriteColor(Writer, Data.Desc.Emissive);
        Writer.WriteValue(Data.Desc.Metallic);
        Writer.WriteValue(Data.Desc.Roughness);
        Writer.WriteValue(Data.Desc.NormalScale);
        WriteGuid(Writer, Data.BaseColorTexture);
        WriteGuid(Writer, Data.MetallicRoughnessTexture);
        WriteGuid(Writer, Data.NormalTexture);
        WriteGuid(Writer, Data.EmissiveTexture);
        return Writer.TakeBuffer();
    }

    bool ReadMaterialPayload(std::span<const uint8> Bytes, FMaterialAssetData& Out, FString& OutError)
    {
        FMemoryReader Reader(Bytes);
        FMaterialAssetData Result;
        Result.Desc.Name = Reader.ReadString();
        Result.Desc.BaseColor = ReadColor(Reader);
        Result.Desc.Emissive = ReadColor(Reader);
        Result.Desc.Metallic = Reader.ReadValue<float>();
        Result.Desc.Roughness = Reader.ReadValue<float>();
        Result.Desc.NormalScale = Reader.ReadValue<float>();
        Result.BaseColorTexture = ReadGuid(Reader);
        Result.MetallicRoughnessTexture = ReadGuid(Reader);
        Result.NormalTexture = ReadGuid(Reader);
        Result.EmissiveTexture = ReadGuid(Reader);
        if (!Finish(Reader, OutError))
        {
            return false;
        }
        Out = std::move(Result);
        return true;
    }

    std::vector<uint8> WriteTexturePayload(const Renderer::FTextureData& Data)
    {
        FMemoryWriter Writer;
        Writer.WriteValue(static_cast<uint8>(Data.Format));
        Writer.WriteValue(static_cast<uint32>(Data.Mips.size()));
        for (const Renderer::FTextureMip& Mip : Data.Mips)
        {
            Writer.WriteValue(Mip.Width);
            Writer.WriteValue(Mip.Height);
            Writer.WriteValue(Mip.RowPitch);
            WriteList(Writer, Mip.Bytes);
        }
        return Writer.TakeBuffer();
    }

    bool ReadTexturePayload(std::span<const uint8> Bytes, Renderer::FTextureData& Out, FString& OutError)
    {
        FMemoryReader Reader(Bytes);
        Renderer::FTextureData Result;
        const uint8 Format = Reader.ReadValue<uint8>();
        const uint32 MipCount = Reader.ReadValue<uint32>();
        bool bValid = Format <= static_cast<uint8>(Renderer::ETextureFormat::BC7) && MipCount > 0 && MipCount <= 15;
        Result.Format = static_cast<Renderer::ETextureFormat>(Format);
        for (uint32 Level = 0; Level < MipCount && bValid && !Reader.HasError(); ++Level)
        {
            Renderer::FTextureMip Mip;
            Mip.Width = Reader.ReadValue<uint32>();
            Mip.Height = Reader.ReadValue<uint32>();
            Mip.RowPitch = Reader.ReadValue<uint32>();
            ReadList(Reader, Mip.Bytes);
            // Cada nivel mide la mitad que el anterior, y sus bytes son los que la GPU va a leer.
            const uint32 Width = Level == 0 ? Mip.Width : std::max(1u, Result.Mips[0].Width >> Level);
            const uint32 Height = Level == 0 ? Mip.Height : std::max(1u, Result.Mips[0].Height >> Level);
            bValid = Mip.Width > 0 && Mip.Height > 0 && Mip.Width <= MaxTextureSize && Mip.Height <= MaxTextureSize &&
                     Mip.Width == Width && Mip.Height == Height &&
                     Mip.RowPitch == Renderer::ComputeRowPitch(Result.Format, Width) &&
                     Mip.Bytes.size() == size_t{Mip.RowPitch} * Renderer::ComputeRowCount(Result.Format, Height);
            Result.Mips.push_back(std::move(Mip));
        }
        if (!bValid)
        {
            OutError = FARO_TEXT("Assets", "DatosTextura", "los datos de la textura no son coherentes con su tamaño y su formato.").ToString();
            return false;
        }
        if (!Finish(Reader, OutError))
        {
            return false;
        }
        Out = std::move(Result);
        return true;
    }

    namespace
    {
        // Un sonido sin comprimir empieza por su frecuencia, que nunca es cero: el cero anuncia uno comprimido.
        constexpr uint32 CompressedSoundMark = 0;

        void WriteCueNode(FMemoryWriter& Writer, const Audio::FSoundCueNode& Node)
        {
            Writer.WriteValue(static_cast<uint8>(Node.Type));
            WriteGuid(Writer, Node.Sound);
            Writer.WriteValue(Node.MinSemitones);
            Writer.WriteValue(Node.MaxSemitones);
            Writer.WriteValue(Node.VolumePercent);
            Writer.WriteValue(static_cast<uint32>(Node.Children.size()));
            for (const Audio::FSoundCueNode& Child : Node.Children)
            {
                WriteCueNode(Writer, Child);
            }
        }

        // Budget y Depth paran un archivo dañado antes de que agote la memoria o la pila.
        Audio::FSoundCueNode ReadCueNode(FMemoryReader& Reader, int32 Depth, int32& Budget)
        {
            Audio::FSoundCueNode Node;
            Node.Type = static_cast<Audio::ESoundCueNode>(Reader.ReadValue<uint8>());
            Node.Sound = ReadGuid(Reader);
            Node.MinSemitones = Reader.ReadValue<float>();
            Node.MaxSemitones = Reader.ReadValue<float>();
            Node.VolumePercent = Reader.ReadValue<int32>();
            const uint32 Count = Reader.ReadValue<uint32>();
            if (--Budget < 0 || (Count > 0 && Depth >= Audio::FSoundCue::MaxDepth))
            {
                Reader.Skip(Reader.Remaining() + 1); // marca el error
                return Node;
            }
            for (uint32 Index = 0; Index < Count && !Reader.HasError(); ++Index)
            {
                Node.Children.push_back(ReadCueNode(Reader, Depth + 1, Budget));
            }
            return Node;
        }
    }

    std::vector<uint8> WriteSoundCuePayload(const Audio::FSoundCue& Cue)
    {
        FMemoryWriter Writer;
        WriteCueNode(Writer, Cue.Root);
        return Writer.TakeBuffer();
    }

    bool ReadSoundCuePayload(std::span<const uint8> Bytes, Audio::FSoundCue& Out, FString& OutError)
    {
        FMemoryReader Reader(Bytes);
        int32 Budget = Audio::FSoundCue::MaxNodes;
        Audio::FSoundCue Result;
        Result.Root = ReadCueNode(Reader, 1, Budget);
        if (!Finish(Reader, OutError) || !Result.Validate(OutError))
        {
            return false;
        }
        Out = std::move(Result);
        return true;
    }

    std::vector<uint8> WriteSoundPayload(const Audio::FSoundData& Data)
    {
        FMemoryWriter Writer;
        if (Data.IsStreamed())
        {
            Writer.WriteValue(CompressedSoundMark);
            Writer.WriteValue(Data.SampleRate);
            Writer.WriteValue(Data.ChannelCount);
            Writer.WriteValue(Data.CompressedFrames);
            Writer.WriteValue(Data.CompressedPeak);
            WriteList(Writer, Data.Compressed);
            return Writer.TakeBuffer();
        }
        Writer.WriteValue(Data.SampleRate);
        Writer.WriteValue(Data.ChannelCount);
        WriteList(Writer, Data.Samples);
        return Writer.TakeBuffer();
    }

    bool ReadSoundPayload(std::span<const uint8> Bytes, Audio::FSoundData& Out, FString& OutError)
    {
        FMemoryReader Reader(Bytes);
        Audio::FSoundData Result;
        Result.SampleRate = Reader.ReadValue<uint32>();
        if (Result.SampleRate == CompressedSoundMark)
        {
            Result.SampleRate = Reader.ReadValue<uint32>();
            Result.ChannelCount = Reader.ReadValue<uint16>();
            Result.CompressedFrames = Reader.ReadValue<uint64>();
            const float Peak = Reader.ReadValue<float>();
            Result.CompressedPeak = Peak >= 0.0f && Peak <= 1.0f ? Peak : 1.0f; // solo informa
            ReadList(Reader, Result.Compressed);
        }
        else
        {
            Result.ChannelCount = Reader.ReadValue<uint16>();
            ReadList(Reader, Result.Samples);
        }
        if (!Finish(Reader, OutError))
        {
            return false;
        }
        if (!Result.IsValid())
        {
            OutError = FARO_TEXT("Assets", "DatosSonido", "los datos del sonido no son coherentes.").ToString();
            return false;
        }
        Out = std::move(Result);
        return true;
    }
}
