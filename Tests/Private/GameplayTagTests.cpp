// GameplayTagTests.cpp — etiquetas jerárquicas: registro con padres, validación de nombres,
// coincidencia jerárquica y exacta, contenedores, carga desde JSON y guardado por reflexión.
#include "GameplayTags/GameplayTags.h"
#include "Serialization/JsonSerializer.h"
#include "TestFramework.h"

using namespace Faro;

namespace
{
    void RegisterSampleTags()
    {
        FGameplayTagsManager& Manager = FGameplayTagsManager::Get();
        Manager.Clear();
        Manager.RegisterTag("Estado.Aturdido", FText::AsCultureInvariant(FString("aturdido")),
                            FText::AsCultureInvariant(FString("No puede moverse ni actuar.")));
        Manager.RegisterTag("Dano.Fuego");
        Manager.RegisterTag("Dano.Hielo");
        Manager.RegisterTag("Dano.Fuego.Explosion");
    }
}

FARO_TEST(GameplayTags, RegistryAndNames)
{
    RegisterSampleTags();
    FGameplayTagsManager& Manager = FGameplayTagsManager::Get();
    // Registrar "A.B" registra "A".
    FARO_EXPECT(Manager.IsRegistered("Estado") && Manager.IsRegistered("Dano") && Manager.IsRegistered("Dano.Fuego.Explosion"));
    FARO_EXPECT(Manager.GetAllTags().size() == 6);
    // Sin distinguir mayúsculas, como FName.
    FARO_EXPECT(FGameplayTag::RequestTag("estado.aturdido").IsValid());

    FARO_EXPECT(!FGameplayTag::RequestTag("Estado.Atrudido", false).IsValid());
    FARO_EXPECT(!Manager.RegisterTag("Dano..Fuego"));
    FARO_EXPECT(!Manager.RegisterTag(".Dano"));
    FARO_EXPECT(!Manager.RegisterTag("Dano.Fuego."));
    FARO_EXPECT(!Manager.RegisterTag("Dano Fuego"));
    FARO_EXPECT(!Manager.RegisterTag(""));
    FARO_EXPECT(FGameplayTagsManager::IsValidTagName("Objeto.Llave_Roja.N2"));

    const FGameplayTag Stunned = FGameplayTag::RequestTag("Estado.Aturdido");
    FARO_EXPECT(Stunned.GetDisplayName().ToString() == FString("aturdido"));
    FARO_EXPECT(!Stunned.GetDescription().IsEmpty());
    // Sin textos propios, el nombre legible es el propio nombre de la etiqueta.
    FARO_EXPECT(FGameplayTag::RequestTag("Dano.Hielo").GetDisplayName().ToString() == FString("Dano.Hielo"));
    FARO_EXPECT(Stunned.GetDepth() == 2 && Stunned.RequestDirectParent() == FGameplayTag::RequestTag("Estado"));
    FARO_EXPECT(!FGameplayTag::RequestTag("Estado").RequestDirectParent().IsValid());

    const FGameplayTag Damage = FGameplayTag::RequestTag("Dano");
    FARO_EXPECT(Manager.GetChildTags(Damage, false).size() == 2);
    FARO_EXPECT(Manager.GetChildTags(Damage, true).size() == 3);
}

FARO_TEST(GameplayTags, HierarchicalMatching)
{
    RegisterSampleTags();
    const FGameplayTag Damage = FGameplayTag::RequestTag("Dano");
    const FGameplayTag Fire = FGameplayTag::RequestTag("Dano.Fuego");
    const FGameplayTag Explosion = FGameplayTag::RequestTag("Dano.Fuego.Explosion");
    const FGameplayTag Ice = FGameplayTag::RequestTag("Dano.Hielo");

    FARO_EXPECT(Explosion.MatchesTag(Fire) && Explosion.MatchesTag(Damage) && Explosion.MatchesTag(Explosion));
    FARO_EXPECT(!Fire.MatchesTag(Explosion)); // El padre no cumple al hijo.
    FARO_EXPECT(!Ice.MatchesTag(Fire));
    FARO_EXPECT(Fire.MatchesTagExact(Fire) && !Explosion.MatchesTagExact(Fire));
    FARO_EXPECT(!FGameplayTag().MatchesTag(Damage) && !Damage.MatchesTag(FGameplayTag()));

    FGameplayTagContainer Hits;
    FARO_EXPECT(Hits.AddTag(Explosion));
    FARO_EXPECT(!Hits.AddTag(Explosion));      // Sin repetir.
    FARO_EXPECT(!Hits.AddTag(FGameplayTag())); // Las inválidas no entran.
    FARO_EXPECT(Hits.HasTag(Damage) && Hits.HasTag(Fire) && !Hits.HasTagExact(Fire) && !Hits.HasTag(Ice));

    FGameplayTagContainer Query;
    Query.AddTag(Ice);
    Query.AddTag(Fire);
    FARO_EXPECT(Hits.HasAny(Query) && !Hits.HasAll(Query) && !Hits.HasAnyExact(Query));
    Hits.AddTag(Ice);
    FARO_EXPECT(Hits.HasAll(Query) && !Hits.HasAllExact(Query));
    FARO_EXPECT(Hits.ToString() == FString("Dano.Fuego.Explosion, Dano.Hielo"));

    const FGameplayTagContainer Empty;
    FARO_EXPECT(!Hits.HasAny(Empty) && Hits.HasAll(Empty));
    FARO_EXPECT(Hits.RemoveTag(Ice) && !Hits.RemoveTag(Ice) && Hits.Num() == 1);
}

FARO_TEST(GameplayTags, JsonRegistrationAndReflection)
{
    FGameplayTagsManager& Manager = FGameplayTagsManager::Get();
    Manager.Clear();
    FJsonValue Json;
    FARO_EXPECT(FJsonValue::Parse(R"({"Tags": [
        {"Name": "Objeto.Llave.Roja", "DisplayName": "llave roja", "Description": "Abre la puerta del faro."},
        {"Name": "Mal..Nombre"},
        {"Name": "Objeto.Moneda"}
    ]})",
                                  Json));
    FString Error;
    FARO_EXPECT(Manager.RegisterTagsFromJson(Json, &Error) == 2);
    FARO_EXPECT(!Error.IsEmpty());
    FARO_EXPECT(Manager.IsRegistered("Objeto.Llave") && Manager.IsRegistered("Objeto.Moneda"));
    FARO_EXPECT(FGameplayTag::RequestTag("Objeto.Llave.Roja").GetDisplayName().ToString() == FString("llave roja"));

    // Contenedor como struct reflejado: ida y vuelta por JSON.
    FGameplayTagContainer Inventory;
    Inventory.AddTag(FGameplayTag::RequestTag("Objeto.Llave.Roja"));
    Inventory.AddTag(FGameplayTag::RequestTag("Objeto.Moneda"));
    const FString Text = FJsonSerializer::ToString(Inventory);
    FGameplayTagContainer Loaded;
    FARO_EXPECT(FJsonSerializer::FromString(Text.View(), Loaded));
    FARO_EXPECT(Loaded.Num() == 2 && Loaded.HasTagExact(FGameplayTag::RequestTag("Objeto.Moneda")));
    FARO_EXPECT(Loaded.HasTag(FGameplayTag::RequestTag("Objeto.Llave")));
    Manager.Clear();
}
