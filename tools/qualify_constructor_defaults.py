#!/usr/bin/env python3
"""Pinned installed export trie and normal constructor/default-copy proof.
No installed code execution, generated actor, or original binary modification."""
import hashlib,mmap,struct,sys
binary=sys.argv[1]
ranges={
"14e82c:14e83c":"688abafa0b135f7c56369906d2c49acb5e7842477274c876479811e0ba051d15",
"14e8cf:14e8fe":"5c46f1040f28f9616ce7d286ed9c9711a79713be89b1d61e34739a18990b35e9",
"14e9a8:14e9be":"462080f1a28844400b75fb094aba7a4d5a199e227d59db81418d33683bf9b00b",
"13869b:1386b4":"e458bc8f0e2db43d40fa340e6c803a37ec152adbb5af4c5dc2c02a791bc413cf",
"11d3346:11d33c4":"dba9a60b661221b713e222fc27268dcc5da7e0a68fa02932bd98fa03b8897eb9",
"ec2460:ec24bd":"652cf48db76fea87e4f1a0bdf1c467a08639a9a005c4bccdc4551007ddd6bb9a",
"ec0937:ec0980":"96501048906f3a2af0eb13a48e8d72595e2abab29afe8875a66916f239e94fac",
"ecd5c9:ecd61c":"be8f197f629a296f87693a5d41c2cbfd1547e3dc63872d1285d11b38c8d99641",
"1270f0:127100":"f1697e72379387b75e19adf2c9a46a314c563bd21d472ed7990c2299d3715d52",
"ec09a0:ec0a00":"0444d41d9c17deb56d3f165c3249f95f5b09fc4c0eee53eae0bdcda98aa4c84d",
"7e9070:7e90d0":"a15d6ba05514f07775d73003d5e538ec7412d5dd979f8a6a34eecfd6e11fb3cd",
"7e8dd0:7e8e30":"497267071f1f66b828ca751345f9af723d6081cbfdde31ddddf4c1007fb07e81",
"feaf0:feb00":"73541726a60070b66b1f9c8d4c658f7132820422f03049c13e6fa17d6a75ef77",
"fff537:fff59f":"e7a8282f8b9e080ba8bbd394baec7e977fd169f621d04e853962c58ec647b3b4",
"1283cf:1283e0":"1b8122ea0bfa147eef4082afbff3520b8d4d1aad771746654ed2a733464f84e6",
"b5b428:b5b436":"6cc2133e506f348af76094cf0a8547e9ff1423e876a5609fc0262bd06966660c"}
expected={
"__ZN7UObject20StaticAllocateObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_S2_P22FObjectInstancingGraph":0x10014cd70,
"__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph":0x100128360,
"__ZN7UObject14InitPropertiesEPhiP6UClassS0_iPS_S3_P22FObjectInstancingGraph":0x100138610,
"__ZN6UClass16GetDefaultObjectEj":0x1011d3300,
"__ZN7UObjectC2Ev":0x1001270f0,
"__ZN7UObject33InitializeIntrinsicPropertyValuesEv":0x1000feaf0,
"__ZN9AGameInfo19InternalConstructorEPv":0x100ec09a0,
"__ZN13AXComGameInfo19InternalConstructorEPv":0x1007e9070,
"__ZN31AXComMainMenuGameInfoNativeBase19InternalConstructorEPv":0x1007e8dd0,
"__ZN9AGameInfo30GetPrivateStaticClassAGameInfoEPKDs":0x100ec08e0,
"__ZN5AInfo26GetPrivateStaticClassAInfoEPKDs":0x100ec2420,
"__ZN6AActor9execSpawnER6FFramePv":0x100fff1f0,
"__ZN6UWorld10SpawnActorEP6UClass5FNameRK13Feral_FVectorRK8FRotatorP6AActorjjSA_P5APawnjP6ULevel5ETeam":0x1000677e0,
"_GWorld":0x1035f2d20}
ranges.update({
"606b69:606be1":"a92f0cc06d9723e1915a5840faa4be214197184a1631b314726c417de545d3ab",
"607be9:607bf4":"3f44c299c9cdd198804cc8a70b6f05ded7b902be621b649ad292348d895233f5",
"969525:969554":"ce8ae160863ef0b11a5c91ebc8e28aa2457009e5b1c9d2f06cce1e445f81fd4f",
"73be4:73c05":"986d9fe32e0e01d48547f5c24f70f225141712e5650e5455f4e53b761c6c44d4",
"96a7f0:96a916":"6626a7bf749ed2ee9ffae3c507234a00f33a0719d8a87cf2eef0c7217367f8c3",
"96a916:96a942":"815532819b6433d8cf8b565ef75c7fe30b12e7057d516863fc889e2d5398b72a",
"96a9ed:96aaa2":"af8091b6e49879e4670f51c4da67def934f03921d59d10e1d89c2d0e14fbd545",
"96aac3:96ab93":"93b3f3c4d9fb2a64716c521b76fc0f3728c309b07cd43bf16ee16e828052b68c",
"974bfe:974c1d":"ebbfcd6cc9f61deb74d17808d8e5e584b9d75dde27aa89fc7f1ce0b01c759ae5",
"976306:97634d":"980f654ade0e1cd85bf1332f6f55b0357cc0081a24173d6352fd32be03b85074",
"67700:677e0":"fac66dc4a88a139802ca9df7499bc988e035924225de268275e87a4d58e0cc5f"})
expected.update({
"__ZN11UGameEngine7LoadMapERK4FURLP13UPendingLevelR7FString":0x100604dd0,
"__ZN7UObject11LoadPackageEP8UPackagePKDsj":0x10014bfa0,
"__ZN7UObject23StaticFindObjectCheckedEP6UClassPS_PKDsj":0x100137be0,
"__ZN7UObject9AddToRootEv":0x10011c510,
"__ZN6UWorld4InitEv":0x10096a7f0,
"__ZN6UWorld9SerializeER8FArchive":0x100969510,
"__ZN10ULevelBase9SerializeER8FArchive":0x100073bd0,
"__ZN7UObject9SerializeER8FArchive":0x1000fcf00,
"__ZNK6ULevel12GetWorldInfoEv":0x100067700,
"__ZNK6UWorld11GetGameInfoEv":0x100976300,
"__ZN6UWorld11SetGameInfoERK4FURL":0x1009742a0,
"__Z19MakePrimitiveOctreej":0x100315ae0,
"__Z13AllocateSceneP6UWorldjj":0x10106fa40,
"__ZN6UWorld10SpawnBrushEv":0x10006a180,
"__ZN6UModelC1EP6ABrushj":0x1002fa410,
"__ZN6ULevel13SortActorListEv":0x1000787c0})
ranges.update({
"b69b84:b69b9f":"09f2f97034487da14b1c33d0b317cb7739ef527e9b9ba2aa7ddbc35c5191cee6",
"b6a538:b6a5bb":"216410eaec7f1f0b4671553e5d57dd9bf411b47f100cc6beff8620c4ac02135e",
"b6a80f:b6a829":"8f6dc0a4defcc7fb18e8a2291ab79af54e9608312e2a196ed6497a60e27b0bfc",
"11b36c7:11b36fd":"20dca0dbcdee2a2e6d2900fc63532c73de55932efdc99aab28b605916912c36c",
"11b373e:11b3750":"c6386e4a968a432da0feb813ad840cb4229c112f0ed817031ed31d6fff34ba1f",
"11b93e0:11b9409":"fd6f8d001475039c9678325d67aae2f6f83cb012a0c72f42ddfe77c89da1a54e",
"6a180:6a210":"9d86d2c4395f2736c3ec4972fc7b52c8174da8a380c293ec5fac9a0f0457043e",
"2f8e30:2f8f00":"02260816488363ae00749505a4bf65311194074123d2e15f4c0fbe9d97010c48",
"2f6e40:2f6e70":"14852d9c20b46095891e1083724b4e75904ac90900f9a461b959ce407b3c09e9",
"b8deb0:b8e1b0":"e600de4ac993dcb08053733af2bce0ff8c0ff478c80656aaa442d7489fa82fb1"})
expected.update({
"__ZN11ULinkerLoad12CreateExportEi":0x100b68f80,
"__ZN11ULinkerLoad13IndexToObjectEi":0x100b8deb0,
"__ZN11ULinkerLoad7PreloadEP7UObject":0x100b8e700,
"__ZN6UModel27GetPrivateStaticClassUModelEPKDs":0x1002f8e30,
"__ZN6UModel9SerializeER8FArchive":0x1002f6e40,
"__ZN6UModel18PrivateStaticClassE":0x103564cc8,
"__ZTV18UComponentProperty":0x10322e7a8,
"__ZTV15UObjectProperty":0x10322e408,
"__ZTI18UComponentProperty":0x10322eb30,
"__ZTI15UObjectProperty":0x10322e790,
"__ZNK15UObjectProperty13SerializeItemER8FArchivePviS2_":0x1011b9370,
"__ZN9UProperty9SerializeER8FArchive":0x1011b3520,
"__ZN15UObjectProperty9SerializeER8FArchive":0x1011b93e0,
"__ZN6ABrush27GetPrivateStaticClassABrushEPKDs":0x100ec3870,
"__ZN6ABrush18PrivateStaticClassE":0x1036423b0,
"__ZN6ABrush34InitializePrivateStaticClassABrushEv":0x100ec3960})
ranges.update({'b64630:b64688': 'abf78eca6ccf0614c0184d5d1bf16f19119b8e83b0b982ab3507f0d70a3e0e64', 'b8e8e4:b8e941': '4913287375ce30657c01a50fb39fefcb93ff0ebf8fd0739ec35245f54bbede75', '6e2440:6e2490': '7d919be17d645fe8680fa9ed80f369dff811bd825def18ddf71c0217ae5c5633', '6a6000:6a6050': '7b935a491a601d0c2daadb0ab4a106462c3541890d022c3699538f617650c1d3'})
expected.update({"__ZN10UComponent12PreSerializeER8FArchive":0x100b64630,"__ZN20UStaticMeshComponent9SerializeER8FArchive":0x1006e2440,"__ZN22USkeletalMeshComponent9SerializeER8FArchive":0x1006a6000})
ranges.update({'2f6e63:2f6f2e': '24984a9a5e2df675500123d4e38969c218bccd57e34d39b2319e684f1498f185', '2f6fbf:2f7057': '995c57ef06b92becad2bc12a51d5c4cdd15e1388cda3644c2af669f851950cda', '2f7330:2f7410': '0ee38882b94dd1e8351c5163a379e8180a72e80071d23456ba928321948c9ec5', '2f75d1:2f763d': 'f410fa6fa13edde2a8ab7b3640ea529c328f8fbaf84c7aafc9064e75d9c99ae2', '300fe2:3010b0': '0a0806619bb199b48ae5216a074a61c292c2616ee9c7181146c0bf99e3dd6273'})
expected.update({"__ZNK6UModel18GetNodeBoundingBoxERK8FBspNodeR4FBox":0x100300fb0})
ranges.update({'6d9e80:6d9fca': '40e92dd3c5924497e5c66c3dab7505000c8a385b705e0463833aaddb5e30e730', '6da0b4:6da0e0': '3b8119a7dda9bc9d8def5a766fe2bccb27074d63901d978544897342058ee435', '6d915f:6d91a0': '32af4a0add0df4002a51dd105311a14085706ae6c8d773160d887ba9d018be5e', '6d6fc6:6d7002': 'd6156b17e16451f730a075037557eeef72434b346944f121eac4a48fa29d1daf', '6d7104:6d7120': 'ff4878656a9f2ae030d12e6b5a9011953a49c58d0d084212b2e68dbb75998036', '6d7319:6d7342': 'cdbfb7aaef5b88cde8ef51530a22701fe835dc5fee5280582c8652c7acfca994', '6d7407:6d742c': '65278df02d3b65172c9442aaedc558b2465519890ee613657f6a147269dc2e41', '6d7930:6d796f': '8f2cd67f78bd21970ea7bfbb24707ea4b28d459fc06f31dcb64957c1407a32bc', '711920:711a00': '60f6738b43793fb36764811267073910b1fb78fcec6e7c4c474df502f8b369a4', '6d28fa:6d29bf': '277bbb9cb5467ef424739961e9321ea3029c991941a47d7f76c971113812b859'})
expected.update({"__ZN11UStaticMesh9SerializeER8FArchive":0x1006d9e80,"__ZN21FStaticMeshRenderData9SerializeER8FArchiveP7UObjecti":0x1006d6f50,"__ZN21FPositionVertexBuffer9SerializeER8FArchivejj":0x1006d2740,"__ZN23FStaticMeshVertexBuffer9SerializeER8FArchivej":0x1006d4c70,"__ZN18FColorVertexBuffer9SerializeER8FArchivej":0x1006d3120,"__ZN21FRawStaticIndexBuffer9SerializeER8FArchivej":0x1004e0db0})
ranges.update({'ede970:ede9a0': '5b44242d12a51daa9a6977ab39a2fac01a3b6ac10b65cc58ef00a69c5caa8e3b', 'edead0:edeaf7': '0a5fe4a58c42cddd207dfafee1cd5b2f82bbb572750169d0f1075b3d723eeab4', '1e8c0:1ec8a': '4f3c4543bcfcab9a0d57cd2b9b50ad7eab1ac68c0d3e720f1b3c2048d6cd3a5f', 'b93c90:b93e07': '8a2c6a5d776b0e4a7f41e5ee8f5c0ddd55f15e385397887347a8384b155349f4', '4d7b50:4d7b81': 'a5e6b992c83fa4c74249736a64d06425b8902b7a5a8b6e445264d1be17539f13', '4da6b0:4da735': '031fd1539d435e6d6ff283f5178f415c1e70152aa24c0da9ef5bdea189252dc2', '4daea7:4db165': 'ed081dc6730eeb98021ff6ffe49a0e2492e5e12e945013d7732f685b92c927e6', 'ebe590:ebe5b9': 'f6e4a4d36535490e555022f3a96a7af6117c7e2cb7912dfbc4f5a3ffc2d9225a', '6cf030:6cf059': '33d695208a1a47308cdf92ddc3907c99cb931d7d7ee3a0bcb7a106768aee19f5', '6cf200:6cf229': '8e4dce5e5cd7dc160ea334d3055310273545bdf569c457a2a53e8103d8df0a25', '12717c0:12717f7': '7be6aa134992227e36de0d2f393c16dee25c860133702d56c92c09ee51fac002', '4d3b60:4d3c4b': '27a3068ed774c2f61975ea482c8c0896b9384c9effde518ac5de432efd8a7550', '4d4180:4d418a': '3db596c86f931ea52a2db62037e4daa5ad1eda87ea057b8e4c63f669669439e5', '6e2300:6e2360': 'dcd099fc35e840fbcc74acf9028d91bb34da373fa32c284620e0fe3bf866acfc', '4db850:4db980': '9747ee429c15a67579918b3bd5998c7538d5378f456169150bb60cbfd3d5ca5d'})
expected.update({"__ZN6AActor24UpdateComponentsInternalEj":0x100ede970,"__ZN15UActorComponent15UpdateComponentEP15FSceneInterfaceP6AActorRK7FMatrixj":0x100edeb20,"__ZN19UPrimitiveComponent16SetParentToWorldERK7FMatrix":0x1004d7b50,"__ZN19UPrimitiveComponent21SetTransformedToWorldEv":0x1004da6b0,"__ZN11FGlobalMathC1Ev":0x100b93c90,"_GMath":0x1035d5b10,"__ZN6AActor19InternalConstructorEPv":0x100ebe590,"__ZN20AStaticMeshActorBase19InternalConstructorEPv":0x1006cf030,"__ZN16AStaticMeshActor19InternalConstructorEPv":0x1006cf200,"__ZN15AXComLevelActor19InternalConstructorEPv":0x1012717c0,"__ZN19UPrimitiveComponent19InternalConstructorEPv":0x1004d3b60,"__ZN20UStaticMeshComponent19InternalConstructorEPv":0x1004d4180})
ranges.update({'6e1d70:6e1e2f': '36a93ec96e3c555b5aca0371ece82540738ee046d7c85cb998d6ce16a4404645', 'df6ef0:df6fed': '9dbbe6bbe1d727a215007850008c87276c163d4188e9a6a6e3375fa51c9c6b79', '248490:248500': 'b0438de3b9a1d47b938757288bfa9d82528f196f4064ec00de67008f757b4b0a', '2483f0:24848c': 'd4f93c4eb7d7f7b03fce3f1b0dc2c29d01d1ef16c068a7fa4e1c28b4fa19d17a', '248140:248220': '9928b6b9701ed27f42bcf4c8854e811913208d6361f0a0db8416eaf9fc857b17', '6d8d00:6d8e0c': '15f4c5d17dc30ec70abd71bdd4830a791c2154ebe5164b0b50c700435a48e8e1', 'b95b30:b95b67': '8832f62517b7fcb14b411161d50da7d6cf3e3968a94c08e77a77415542860c60', '8644c0:864500': '03f7d2e99fc6a08fbcf09d24027b18401733d4f0cbca3cd3df66a6bfc9897743', '8810d0:881187': '0423945cf9565d813ee535b1f2b641b6d043aeaa98cae57ec1ceb65f5c3ebbb9', '8805b0:8806b0': 'da293a31e7bf035cbb01ce1b3937ffd61bdb1f0e59226dd8c0e11d6fb8ab9c86', '875b10:875bb0': '152cf90b7362ec13d6265c49e057f7ed98e263f06dbc66070c6ad77585b0768a'})
expected.update({"__ZNK20UStaticMeshComponent11GetMaterialEii":0x1006e1d70,"__ZN25UMaterialInstanceConstant24GetTextureParameterValueE5FNameRP8UTexture":0x100df6ef0,"__ZN10UTexture2D9SerializeER8FArchive":0x100248490,"__ZN16FTexture2DMipMap9SerializeER8FArchiveP7UObjecti":0x100248140,"__ZN16FUntypedBulkData9SerializeER8FArchiveP7UObjecti":0x1011ee480,"__ZN21FStaticMeshRenderData18SetupVertexFactoryER19FLocalVertexFactoryP11UStaticMeshP18FColorVertexBufferP15FUVVertexBufferP20FTangentVertexBuffer":0x1006d8a70,"__ZN8FRotator13MakeFromEulerERK13Feral_FVector":0x100b95b30,"__ZN16UInterpTrackMove19InternalConstructorEPv":0x1008644c0,"__ZN16UInterpTrackMove15GetMoveRefFrameEP20UInterpTrackInstMove":0x1008810d0,"__ZN16UInterpTrackMove21GetKeyTransformAtTimeEP16UInterpTrackInstfR13Feral_FVectorR8FRotator":0x1008805b0,"__ZN20UInterpTrackDirector18GetViewedGroupNameEfRfS0_":0x100875b10})
expected.update({
 "__ZN13USkeletalMesh9SerializeER8FArchive":0x100699f30,
 "__ZN15FStaticLODModel9SerializeER8FArchiveP7UObjecti":0x100695290,
 "__ZlsR8FArchiveR25FSkeletalMeshVertexBuffer":0x100691ea0,
 "__ZN25FSkeletalMeshVertexBuffer9SetVertexEjRK15FSoftSkinVertex":0x100694150
})
ranges.update({
"699f30:69a07f":"4b102ca091280101668fbbaa6653357924d947d728027c30107562185e46df7d",
"69ae80:69b0d0":"9e3894a59b9a43d606def71008b811f7a0c18dc5ce1633a04d268b8fb7aaeeaf",
"69b0d0:69b340":"b657d2eacea4f1567743c660f0210d9b134709f6af22cbcfd38ec4cbf658ea17",
"695290:695653":"3f6eb05d0756c29cebbe60fc8f99465de0b86747b255a958852aa2ad770d1585",
"695120:695288":"faa6a4e18d725190255aa39ac3bb29a447cc849670e884464b2c78a6dc715ef6",
"6eb4a0:6eb65c":"a1eac8d766a6e196a29350351b58f8da8582100b526a959f1efb8fd13662dbb0",
"694150:69430c":"c30ffd37e9439dca920017d82dd7f1def7f7522926c4fb9dc02f1cbd4f6afbfa",
"691ea0:6921f6":"cacb2fa06e567bdc1218ae54459bc06d25c0f20ecb90ca4077e2d3c93621fa9d"})
expected.update({
 "__ZN12UShaderCache9SerializeER8FArchive":0x1004ea380,
 "__ZN18FMaterialShaderMap9SerializeER8FArchive":0x1009c2260,
 "__ZN7FShader9SerializeER8FArchive":0x1004fbe00
})
ranges.update({
"4ea380:4ea66c":"bda1acabff43dfcf79d419caf7cf9d34c3e8f6f1cf1ed6e9263b2ca8a775b7c5",
"4eaa35:4eac22":"a0d90668b3610336fe4897338df1d9193ea6bd4868213495c61dee2a8205943a",
"4fbe00:4fc080":"38671d66ea35b731f067b01e49961bccd93bf720484466e12eefe7975aadb42d",
"9c2260:9c23a0":"9c16ac883599abea0e68ca2c40ebb55005308c5e818996b991189854aa16ce77",
"510290:510520":"26364a032313c3f9087f3de3895b406e10550c1056d1fc08723a4335ce72c7ac",
"50ffe0:510290":"9f125fb13cc0da901f3a894dcb6f5159b8b93d5cbef24b31117c5c1ff4944c99",
"510520:510900":"ecb23bcf3b282fffeea39bd086201cc114ff3a7f94e19f2cd9f3ff124d18ef66",
"510900:510ba0":"ec39a930ff92b6edf854c9e037071e9d979a6cef5b8a8123c671bf6155295a69"})
expected.update({
 "__ZN9UMaterial9SerializeER8FArchive":0x1001dcef0,
 "__ZN17UMaterialInstance9SerializeER8FArchive":0x100df2200,
 "__ZN9FMaterial9SerializeER8FArchive":0x100df2510
})
ranges.update({
"df2200:df2440":"048616289caabc128d95a5f386adeba302b14be9e9b013bd20e54c8bbd2ccef7",
"df2510:df2628":"0ab7021fa8e8fcffd0afd33b589fbc53e2b3f55e65283ca3f5415f6636322f54",
"1dcef0:1dd1d0":"ff4f9f539f690f364e9faf9b7a3169a97e3b47622e780e08c5d0fb23ef77eefd"})
expected.update({
 "__ZN19FLocalVertexFactory7InitRHIEv":0x1001d2e10,
 "__ZN35FLocalVertexFactoryShaderParameters4BindERK19FShaderParameterMap":0x1001d32f0,
 "__ZNK35FLocalVertexFactoryShaderParameters7SetMeshEP7FShaderRK12FMeshElementRK10FSceneView":0x1001d33a0,
 "__ZN16FD3D11DynamicRHI17SetViewParametersERK10FSceneView":0x100c7fba0,
 "__ZN16FD3D11DynamicRHI30SetViewParametersWithOverridesERK10FSceneViewRK7FMatrixRK8FVector4S8_":0x100c7fbc0,
 "_GNullColorVertexBuffer":0x10356c6b0,
 "__ZTI15TGlobalResourceI22FNullColorVertexBufferE":0x103301e20
})
ranges.update({
"1d2e10:1d32a0":"8c4c4054c87a70bd27bef9fb7550a9b2a87242875506a59963c035536482a0c2",
"1d32f0:1d3349":"0ddb4e625d03d8e7c8ecda595de0cca56ce04dee8311cb793bdc692b61c769c2",
"1d33a0:1d35a0":"d5f57f361e84431c0cb4a50959e0bb1520c904f015a7f61bc507bdcbc6979d66",
"524350:524470":"f937eb174c3f3ac423a38c6bac54558217f09d7d6963f3b16c99c155cc1e7149",
"c7fba0:c7fc8a":"31eb2a804c3c455e895f18d848b984fef37fcbd278b35b13ff84eec1386d49f6",
"c7fdae:c7fe19":"a6d2129fbad81ca6648b2db3d87fdd0bd8f7ad02a77ff7cb5e53232d468a7e97"})
expected.update({'__ZN21FUniformExpressionSet9SerializeER8FArchive': 4309647472, '__ZN33FMaterialUniformExpressionTexture9SerializeER8FArchive': 4309666448, '__ZNK33FMaterialUniformExpressionTexture15GetTextureValueERK22FMaterialRenderContextRK9FMaterialRPK8FTexture': 4309666688})
ranges.update({'9c2260:9c2320': 'a678d9149cf1e86f5744ae1c3f87fb386c360ccadddf8a8407ac6e1a7d54a428', 'e00070:e0012b': 'f6ef302596902c43d2cbb48e1766a9c151f06d2b332b63a2bd4e619752f0357d', 'e0012b:e00206': 'e766ff3cc194faa5825a50d8aac2f4dfba46af10333a5cc016e8651a4c2e846f', 'e04b15:e04b7b': 'd7c89567b0d22d52fbf08950cfc6df94f347ed616d4962515f99d531d346447e', 'e04b80:e04bda': '03a83e60609aeb5ce078215619536eeeb56ba40104564ad06cd41ec3339e9aa1', 'df268e:df269a': '61cc54ed760e603d03fe7be9dd1fd76972a745ea44c94ad249151d35e0dcaf8a'})
expected.update({'__ZN25FMaterialShaderParameters4BindERK19FShaderParameterMap16EShaderFrequency': 4305169296, '__ZN30FMaterialPixelShaderParameters4BindERK19FShaderParameterMap': 4305171616})
ranges.update({'9bab90:9bb3c0': '15584ef39e708395e97092d8a69e580d101b30040e07fd1aa3f8cb7607fadf3f', '9bb4a0:9bb8d0': '0984691c635895ec60b098b0d6995aa3517398a9cb60d84ffd3beb189d21cc60'})
expected.update({'__ZNK33FMaterialInstanceConstantResource15GetTextureValueE5FNamePPK8FTextureRK22FMaterialRenderContext': 4309599584, '__ZN9UMaterial24GetTextureParameterValueE5FNameRP8UTexture': 4296914624, '__ZN42FMaterialUniformExpressionTextureParameter24SerializationConstructorEv': 4309667424, '__ZTI42FMaterialUniformExpressionTextureParameter': 4348733216, '__ZTI24FDefaultMaterialInstance': 4348386128})
ranges.update({'e04e60:e04eab': '9c500681d2d157086c2cb8dd5728ec6f4a5a391831f8473ac9ef790e7b796f42', 'e1a870:e1a940': '76cb2d93554add6b5eaa88a1aae9dc5bb9d0119b16a2ff76ad7cc8131ba1557e', 'df4560:df46a3': '28022659bd801f3948ea3efa7f542fe2c52f02c02827adc6a801ae8a15c46c14', '219280:21930e': '1f1ecdf76a620a599efc0b1e99c8304910f3d4f2dafcc27a12bbcd152a3b3ed1', '1db6c0:1db775': '011bb914bcf0bf9fff074ead873ec1d79c1b4bf1253a2fa6b36595e153d75007', 'e01370:e015c0': 'baef24b9b9dcad77546cee12525a491deba317a404e3c68ef5337f7653347bf8'})
expected.update({'__ZN10FSceneViewC2EPK16FSceneViewFamilyP24FSceneViewStateInterfaceiS2_P35FSynchronizedActorVisibilityHistoryPK6AActorPK17UPostProcessChainPK20FPostProcessSettingsP18FViewElementDrawerffffRK7FMatrixSK_RK12FLinearColorSN_SN_RK4TSetIP19UPrimitiveComponent15DefaultKeyFuncsISQ_Lj0EE20FDefaultSetAllocatorERK30FRenderingPerformanceOverridesfj21FTemporalAAParametersyRK8FVector4jRK9TBitArrayI25FDefaultBitArrayAllocatorE': 4312158048, '__ZNK33FMaterialInstanceConstantResource14GetVectorValueE5FNameP12FLinearColorRK22FMaterialRenderContext': 4309599024, '__ZNK19FTextureLODSettings16GetSamplerFilterEPK8UTexture': 4297354320})
ranges.update({'10650eb:1065102': '8f44ce9e44740a0de140d3cbacda4173d687f45bddee061c5511fee78ee6ebf5', 'c7fcf9:c7fd11': '800b747ccff130b3a09c594278cc2693a81e8df2941f1f62fd83afba4be3550b', 'c7fe48:c7fea0': '6916ecc9e94af264052635da8800c380f17694f78de75defb73eda790f93ca8d', '2191f0:21927a': '9f1492ada611dacfe6f4a44ef44d8d2012949e27a2bc88edfc1278d7b4da46bf', 'df4330:df4560': '0be5f4d0fdae1268d6e74971c451d9bff18860a9cb8516e696bedf410dce16d3', '246c50:246c89': 'fa3c0c2b1febc50fbc2723b631f9e84bdf97707a1cde6cf423f7072b88b36731'})
expected.update({'__ZN16FD3D11DynamicRHIC2EP12IDXGIFactory17D3D_FEATURE_LEVEL': 4308094528, '_GPixelFormats': 4348937648, '__ZN19FTextureLODSettings9ReadEntryEiPKDsS1_S1_': 4297343072})
ranges.update({'c85695:c857dd': '085e81d7ebba10b3fa1d03029e5e3063aaccfd4dd52e6ffe6a665814e778ba03', '3378a60:3378a90': '01dba542e592d257b8e7afa4a59fd41d812e0ca75e1eca0b7a3e7804260541c6', '244060:244850': '383a7897fef20f3bd6bf92412ae64475b2c2ffe8c74037cd84f553173d117ff4'})
expected.update({'__ZN16FShaderParameter4BindERK19FShaderParameterMapPKDsj':0x1004FA2E0,'__Z16appInitShowFlagsv': 4312155872, '__ZN19UGameViewportClient19InternalConstructorEPv': 4298287488, '__ZN19UGameViewportClient4DrawEP9FViewportP7FCanvas': 4298296160, '__ZN19FPrimitiveSceneInfoC2EP19UPrimitiveComponentP20FPrimitiveSceneProxyP6FScene': 4312142832, '__ZN20TBasePassPixelShaderI17FNoLightMapPolicyLj0ELj0EE25ConstructCompiledInstanceERKN23FMeshMaterialShaderType29CompiledShaderInitializerTypeE': 4307573056, '__ZN20TBasePassPixelShaderI17FNoLightMapPolicyLj0ELj0EE10StaticTypeE': 4351652248, '__ZNK17FMaterialResource12GetBlendModeEv': 4309658064})
ranges.update({'10646e0:1064847': '0c79eaa6a346a67ea39abc5b011b31ce6a99ec3593b692860b57c6f80be4efc4', '32a980:32aa60': '4e6599cd56b2c044ba6b41838a94dd8ce5abfe40d5b72d072240e215170063e1', '32cd0f:32ce4a': '94b23bf99b409d72c507195013c934a8b1d9858075c4b2e4f435d4e4c37f1948', 'c7a573:c7a59f': '6f7b637890c498b477c6b989803b24baef5d8cbde7a346a95dcb9d8109d234e2', 'c05940:c05982': 'c31892a268f1480830221f73bf89cf3c25fa92979a829d89993761e0c91d3bb4', 'c49d97:c49db3': '4887c7a820762d843bbbab790ece22064bc64bf6c29513024033bfdbf54e23bb', 'c554df:c555e6': '4e02ad7e068a9254807d6e029e2733b006903ac05e747d969279049482d73d79', '9bc862:9bc8a7': '1152be10ded2223e8395a9ec2d7c3ec18a3fd5a41588a369c0defdb07a4d4482', '106196d:106198b': '1de943c170825012432c0ce0628986c3ad4262e07ec5666e343189e8e88088f3', 'dfef30:dfef51': 'a58096dcab31277539de0e2287d6a820e35662e0a289e027df9ee0096d8741fd', 'e029d0:e029e4': '6d276e2a9f5af9fc1afcb7cd133ad2d34d414e10fa16575c08f19d2a71dcfdee'})
ranges.update({
"557910:5579c4":"fa1a2f04b2ac7a239b51e6d955dbb72dad7a81a8c7dbffba298718d05dcf2055",
"ffc4a0:ffc4b8":"0b5d4f0aff9e767ab473e2878f522a0db77f40591dd7e232476cb2eea7a9857b",
"ffc4c0:ffc4fe":"28530267d084a33efc615d560f4c761ebe4e5b5f411251f040eb7f37de4d651e",
"1009c55:1009c96":"d698ad81269ceb27aea8024b7ec601784af0fc246c4ecdfe762c47f3d23da514"})
expected.update({
"__ZN6AActor9execSleepER6FFramePv":0x100557910,
"__ZN6AActor13execPollSleepER6FFramePv":0x100ffc4c0,
"__ZN6AActor12ProcessStateEf":0x101009bf0})
ranges.update({
"1d01f0:1d0299":"880eaf720ff25b5bbebd186d13bf88a9330ea8b1c7ea0cd47c1cf4242fcfe780",
"1d02b0:1d02d9":"0ca613583c7fb2d25e002f114fa45efc0edbcb7ac1449419ec021935fadc3c02",
"b5e030:b5e049":"c95103406f317409e07a71d682ab4e908091caea427894f90410b95a2aa80635",
"b72055:b7209c":"bf750f6c3216e8e83841281674c19d70cdb35450b7ec61fe28ef1c2817db96ec",
"1004aa0:1004b8f":"7154b40357346b681fff1c39508b04cbcf69cb962a2f02fe7abcf058244c79db"})
expected.update({
"__ZN21AX2LocalEnvMapManager42GetPrivateStaticClassAX2LocalEnvMapManagerEPKDs":0x1001d01f0,
"__ZN21AX2LocalEnvMapManager19InternalConstructorEPv":0x1001d02b0,
"__ZN7UObject23execEqualEqual_BoolBoolER6FFramePv":0x100b5df40,
"__ZN7UObject13execJumpIfNotER6FFramePv":0x100b72000,
"__ZN6AActor25GetALocalPlayerControllerEv":0x101004aa0})
ranges.update({
"975000:975040":"49fe2aa65593d26188e8928884a86ff4695529da05a1dfe2a88452d5fafee841",
"336e5d:336ea8":"b8250d54c95e94b60cb8afeb70707bdcae601ab881e6e54c7de3d2bf23bfaca5",
"337031:33709f":"efc0639da2a27c61c5bbbdafa4fccb4b19615dd56dea29143b5bec25e458bbe6",
"6a7b6:6a8a9":"46797bfbb592862fd55fba885f0968f29e15fe4dfa73fa77b3cc2e4d01db7f68",
"6a8a9:6a90d":"cf2ed404a654b4db1b8ef80cd00cd47a270cafcb84784d81aa34fce4312a4001",
"6b230:6b25c":"c5c34d605c0e4d0b3da03c07c303faa4956b486a613e4f8b5c780e470160ecea",
"b5dd30:b5de14":"fa82a8a54a21afadb021d46f7747d4507d6c55243ef2e1f9dad20f17bcce10a8"})
expected.update({
"__ZN6UWorld8IsServerEv":0x100975000,
"__ZN12ULocalPlayer14SpawnPlayActorERK7FStringRS0_":0x100336e40,
"__ZN6UWorld14SpawnPlayActorEP7UPlayer8ENetRoleRK4FURLRK12FUniqueNetIdR7FStringh":0x10006a350,
"__ZN7UObject19execAndAnd_BoolBoolER6FFramePv":0x100b5dd30,
"_ENGINE_GetUniqueNetId":0x1035cc2f0,"_ENGINE_Login":0x1035cc490,"_ENGINE_PostLogin":0x1035cc840})
ranges.update({
"11f9dd7:11f9e47":"c8c8eee899399bd796cf4c7b5b72e326b6e415726a210bf755c25ff40103e177",
"67885:67913":"a57c5190c0375c147cbf65c02948b9aafff6a76264875166b6e852cf56f57a0d",
"679ca:67b00":"460cce604c2e9d21d6c476f9e276be77e91ae60152d1d0fff0af050308c787d8"})
expected.update({"__ZN6UClass9SerializeER8FArchive":0x1011f9dc0,"__ZN6UState9SerializeER8FArchive":0x1011f7cc0})
ranges.update({
"128290:128358":"83166b7ec58c7bf089c6bdbf3db9bc9a7145d9f5820438f8d9e97842db2e1202",
"139ff6:13a0d9":"4cffc4da6919cfa940cb8d845c8d34dd92aca8f80303656b7d68626f5aac56bb",
"688b0:68953":"56dd063c71e1fb894dc301f4806e1bffb14c06a1a2d4db3b0e61b2086a2f0400",
"ecfba0:ecfc05":"e8b7c52e0ad5c74a85492200b5d68c1c1f81b248915aa9a329a94ec48ce4c620",
"ecfd43:ecfe2d":"41e71eab6e4810fa981eddcd80b74ee4759f3542adf8e05f88dc09060e979f8f",
"12d550:12d641":"31776b2b587fce3831a68ddb41776e988ceb83f9cec3d90e95952c98bcb3609d",
"96cfa0:96d042":"dc10a189fe84223eaa28240a8438273eda6e705d5944d2d79b1d1fa4eab9ce1d",
"9759be:975a6e":"4dafbc1f5c3fffea40db37e0e466c75ad203d62c1fc640ff9c76ab5b9e00ad12",
"689e8:689fb":"72ac8897e2eaddfa799286aa89e733dd6999de3b4544e3f4d19c4a88003fe8a1",
"6995b:69970":"12697c28cfd6021ddd5391f9913321fc42a09bd5466fb10e8b59573823a5fe37",
"71ffd0:720013":"a5196f4c3393570c5693d7cb59eba140a44188802c03002e697ef0f8238b223e",
"70680:70758":"5bf7306e10382072d5a7771cca3af20b2081a2d98046b2c4584e8c3431d49864",
"70760:707a4":"bf678599d4174d73dc4f70f32e7cc1404783c3f43690aaf1415a723242235d3b",
"b6d1fb:b6d275":"3e5eaa29535c53bb8452f648611d0008e994a2318dcd69ad431a3ca37788a8d3",
"b6d557:b6d58f":"2c46d1d3dfd3640e822cba42c7741ea4c0973bb350cba468f91fa19cdc322689",
"ebe590:ebe5b9":"f6e4a4d36535490e555022f3a96a7af6117c7e2cb7912dfbc4f5a3ffc2d9225a"})
expected.update({
"__ZN7UObject20MakeUniqueObjectNameEPS_P6UClass5FName":0x100128290,
"__ZN7UObject9AddObjectEi":0x100139f80,"__ZN10ULevelBase15AddActorToLevelEP6AActor":0x1000688b0,
"__ZN6AActor8SetOwnerEPS_":0x100ecfba0,"__ZN7UObject13InitExecutionEv":0x10012d550,
"__ZNK6UWorld12HasBegunPlayEv":0x10096cfa0,"__ZN6UWorld9BeginPlayERK4FURLj":0x100975330,
"__ZN6UWorld17CheckEncroachmentEP6AActor13Feral_FVector8FRotatorj":0x1000689b0,
"__ZN6AActor10InitRBPhysEv":0x10071ffd0,"__ZN6AActor13PostBeginPlayEv":0x100070680,
"__ZN6AActor12PreBeginPlayEv":0x100070760,"__ZN7UObject9GotoStateE5FNamejj":0x100b6d180,
"__ZN6AActor19InternalConstructorEPv":0x100ebe590,"_ENGINE_GainedChild":0x1035cc190,
"_ENGINE_SetInitialState":0x1035ccaa8})
ranges.update({
"ecfe30:ecfe5d":"4bbd40eb47344264a7f7e0da5a5be1e286755583e07415faeeb0f0269ebcf29f",
"b5e060:b5e110":"d9f1a37a8d2c4614d13f4b45cc94263253b227361dbbf7bacf7b1afc175954bc",
"b5c220:b5c330":"0a06be1b7c7609dfc7f409f72454007caa5a8aaeed1e12da5bdd67a2a63f2558"})
ranges.update({"1000ab0:1000f20":"872c0a801af7dfdc4b4a1963110aef760c0be27d47ce982c2095ba493f79d39d","409990:409b40":"d846b6d4bc142343fb5136c3b71395387b0f9506a6e922f526aa67ab0f5d9901"})
ranges.update({"b5c770:b5c861":"b9206c5bc3e1f40664b706f922e5b54a1cbabc9c035d9d8fec209f01143a186b","b6ec20:b6eca0":"31f0f65b7868c3bb98b540bde6defaeb2cd70527796091d8efbb68514476b802"})
expected.update({"__ZN6AActor17execDynamicActorsER6FFramePv":0x101000ab0,"__ZN7UObject15execLess_IntIntER6FFramePv":0x100b5c770,"__ZN7UObject18execDynArrayLengthER6FFramePv":0x100b6ec20})

ranges.update({
"53308a:533105":"919827e1b6ce21ec7269c32f7ceac85add0ccf3eeae38fe0ea26f2e356a59847",
"53335d:5333c4":"106d00fbc290b806e077d105cc13652db48636f690bb10e94f14354a70f18c62",
"11c3c0:11c3cd":"6202e3f3ba856b1d83a7fa132c5a5d459f79ae9a409da1dfff0b529195618676",
"54d7c0:54d82c":"9805a997d1dc064be43b69040b45d44d062cfac5a05b04d9b92aa15b7ec00f4f",
"54cae0:54cb5d":"2711b1547982506ad86ee871107a3efb0c474779b4aaaaf574cabe730bf96c7a",
"d45d30:d45d63":"6d451dc29dc0da9a04f6d48f346c025020cbf3bcbed1092f3180ac3af9157514",
"d46095:d46109":"acde2db3a61569a7b78b8853866d3cafa8314f640a4fee80a996f14bff7927be",
"d46109:d46189":"530a4606dce7e0afe1279d780075cda4125cb87ededc72cd1f18201d275cabdb",
"d4657e:d465ca":"809c1bd9d3d25c301508900f38a1fd598ffb060a3284ab9acfbded56936cabad",
"d4ddf0:d4ddfd":"aee4f7855104e1a70caf3efd5ee3a4049bcf1c87c189bf7860b056dc9c6841fe",
"d105b0:d107d9":"0e2a78dad42c019177aa56b9207ab2a1d4e91203328737ee8e480d62805ca243",
"120d10:120d19":"8dca7f43ea19a457d435c264922d7caeb7aae709f6da1f69fd3cd1410c5bb4ec",
"d107f0:d1090d":"b26dcb8fb3bfbf3c8fc5921cbb2bd197499930d08a3d9447d932a2e7800a65cb"})
expected.update({
"__ZN11FEngineLoop4InitEv":0x100532ec0,"__ZN7UObject15StaticLoadClassEP6UClassPS_PKDsS4_jP11UPackageMap":0x10014bba0,
"__ZN7UObject19GetTransientPackageEv":0x10011c3c0,"__ZN7UObject16GObjTransientPkgE":0x1034d7b08,
"__ZN8UPackage18PrivateStaticClassE":0x1035f7d10,"_GEngine":0x1035cd268,
"__ZN7UEngine13execGetEngineER6FFramePv":0x10054d7c0,"__ZN7UEngine21execGetContentManagerER6FFramePv":0x10054cae0,
"__ZN11UXComEngine4InitEv":0x100d45d30,"__ZN11UXComEngine17GetContentManagerEv":0x100d4ddf0,
"__ZTV11UXComEngine":0x1031775b8,"__ZN17URedScreenManager18PrivateStaticClassE":0x1035f2920,
"__ZN19UXComContentManager18PrivateStaticClassE":0x1036144b0,"__ZN19UXComContentManager4InitEv":0x100d105b0,
"__ZN10FNameEntry8SetFlagsEy":0x100120d10})
ranges.update({"124054:124074":"c131a1c545572d5a770df494b6dd62464f973d332346dff29fff4f99ad723e80","126a07:126a70":"1272226fb41dbf8631fc0b5882c3a672e0db13bdc02a1e9ad1b9151458dd011e"})
expected.update({"__ZN5FName10StaticInitEv":0x100122140,"__ZN5FName8HardcodeEP10FNameEntry":0x100120d20})

ranges.update({
"5b3710:5b3767":"e54c5041d6b0d73749922a4227280e11d5ef1ac5e981814b305e1b836cb4f3dd",
"5b3600:5b365c":"72596a8d3a382835bf2d2ac398c0a485294839fe2a6e8743b4eb5d0263a0bba6",
"5b3660:5b3673":"e8cddd8c5e863ef3a21384840071c7b5e31b862e39cc8728a6454126531b3f0f",
"1999bf0:1999c30":"5ee5668906b767dcff54ca7ce32fbb813e1fbe5f0ce57e51c038e12ae9569f4f",
"199fe00:199fe33":"7e6022fad2e6a08a63cc2e4e6bec5e72385519b3a5a5eb1dafa977778a0f1985",
"158d270:158d27a":"ab0d199e207876ff36b42371b9dd9fd85307760b37429d1ed309164e26f14cfc",
"1540090:154009a":"b828229179447147849e8632f091fd544cd5164db50de8ce2c95d66e77487f8a",
"1604e20:1604e2c":"bf5abc129699ca5ea78d3924ac4f2d7cb7ea91bb0769f85b87c0c6003356cca0",
"1604d40:1604d9d":"364508063cfa093bd09962b93383a12276988cb63804976ea0b3ae53b82bc838",
"d46189:d461fa":"bceb8a72040c4e14b4e7ca16c1616676b3c2841fa8399a146a41f116162f26ec",
"54b4d0:54b54a":"2bcfbcef64e1f5000ca6c8b49ab5beb6b134bfebb93ef51ce79d2cbb6f8c61f3",
"5b3980:5b3993":"40d2d78c25ceadf09cc64748477ccbcfdf6b9fa1394bfc7db573972b307d2b35",
"5a0f80:5a10aa":"314034c5e26df5c142ed7e5bac35df30e02d4749b3ea20f33ac290befa809e51",
"1cb150:1cb32a":"c676967ba5ad1c790199eede2da3c5b3a86f562db30a5e7866560050678ddb75"})
expected.update({
"__ZN7UEngine18PrivateStaticClassE":0x1035cd368,"__ZN7UEngine14GetARandomSeedEv":0x1005b3710,
"__ZN7UEngine14SetRandomSeedsEi":0x1005b3600,"__ZN7UEngine11GetSyncSeedEv":0x1005b3660,
"__ZN7UEngine19execGetLastInitSeedER6FFramePv":0x10054b4d0,"__ZN7UEngine22SetLoadRandomSeedValueEi":0x1005b3980,
"_QueryPerformanceCounter":0x101999bf0,"_macdoze_srand":0x10199fe00,"_macdoze_rand":0x10199fe10,"_GSRandSeed":0x1035f0390,
"__ZN9UNameList19InitializeNameListsEv":0x1001cb150,"__ZN9UNameList18PrivateStaticClassE":0x10355e380,
"_ENGINE_OnEngineInit":0x1035cc678,"_XCOMGAME_BuildLocalization":0x1035f0fe0,
"__ZNK7UObject19FindFunctionCheckedE5FNamej":0x10012e970})
ranges.update({"b79ef0:b7a278":"61424b796d56e2f2ebd437291f32274aa666acc6097b4ae9b3e09a3079bf17e8",
"b6f3c0:b6f5e0":"cb46629ff2e97de49f059885e07ee1798fadf60c6e5ad6ab66c30b8464791bcd",
"d461fa:d462b1":"27b8ee6b07da49064bd49be187d6c95b7772f8d686eaa693406e5ba56e915acc",
"8c2150:8c217f":"0b5b48cbe07532961fff2d439a5ae5547174b6b59216a37f7927ee5624e7d310"})
expected.update({"__ZN7UObject7execNewER6FFramePv":0x100b79ef0,"__ZN7UObject19execDynArrayAddItemER6FFramePv":0x100b6f3c0,
"__ZN15UX2EventManager18PrivateStaticClassE":0x1035f2c20,"__ZN17UAnalyticsManager18PrivateStaticClassE":0x1035f2360,
"__ZN17UAnalyticsManager4InitEv":0x1008c2150,"__ZTV17UAnalyticsManager":0x103103f98})

ranges.update({"12a2ae2:12a490c":"147624e5bc90012dc57daa940b17a06f0fed9bf7af99a20a49e6c5fa91869680",
"1234c20:1234c66":"9d7bbf8e050cf005257d06dc1f441709e295708bea4df0f49d040df5d9116dca",
"8c2150:8c316c":"880aaf71c3378ecad3d3b425ec488f5259b4463edab42248e88f83f2a871ac2a",
"900f90:901169":"aef1d974accf43feefc69e6a99283599a0d151f61f1d2003556b3d5f92e5c9f0",
"9011b0:901512":"94454011ba324f05a74b06afa3fe346edf3a0a76a33f04ef533f15b3f0414de2",
"d4dfb0:d4dfbd":"e1fd12fc113b68512a9d3c6d66e93317011b05678439999e12e9a961399d45fc"})
expected.update({"__ZN24UXComGameState_Analytics22BuildFiraxisMetricsSetEv":0x101234c20,
"__ZN24UXComGameState_Analytics14FiraxisMetricsE":0x10364f768,
"__ZN11UXComEngine15GetEventManagerEv":0x100d4dfb0,
"__ZN15UX2EventManager16RegisterForEventER7UObject5FName15FScriptDelegatehiPS0_jS4_b":0x1009011b0,
"__ZTV15UX2EventManager":0x103109968})
expected.update({"__ZN6AActor29SetCollisionFromCollisionTypeEj":0x100ecfe30,
"__ZN7UObject15execNot_PreBoolER6FFramePv":0x100b5e060,
"__ZN7UObject19execNotEqual_IntIntER6FFramePv":0x100b5c220})
expected.update({"__ZN21UX2AchievementTracker18PrivateStaticClassE":0x1035f2ab0,"__ZN21UX2AchievementTracker4InitEv":0x1008e9030,"__ZTV21UX2AchievementTracker":0x103109698,"_XCOMGAME_OnInit":0x1035f1830,"__ZN7UObject12ProcessEventEP9UFunctionPvS2_":0x100b7b180})
ranges.update({"8e9030:8eb7b4":"fe18f8702c6908878a4b133f9556a5d0ebbbcbed941517c16a8b55a49353fa60"})
expected.update({"__ZN11UXComEngine18GetProfileSettingsEv":0x100d4de00,"__ZN7UEngine22execGetProfileSettingsER6FFramePv":0x10054c870,
"__ZN7UObject25execNotEqual_ObjectObjectER6FFramePv":0x100b4eb00,"__ZN7UObject19execMultiply_IntIntER6FFramePv":0x100b5cf60,
"__ZN7UObject14execAdd_IntIntER6FFramePv":0x100b5cc30,"__ZN7UObject18execGreater_IntIntER6FFramePv":0x100b5c670,"__ZN7UObject14execIntToFloatER6FFramePv":0x100b75aa0})
ranges.update({"d4de00:d4de0d":"8331f7678008050e86dd550465aa126dc2734e3c802d3485766b541e1e35323c",
"54c870:54c8ed":"2b40f05d87363e91b56855fff3966ba1b0cf87829c6634c0d34d11d02a1749c1",
"b4eb00:b4ebf8":"4951bf834c912d26b557aceb0ae623317c98676dd74e8975e6224c1784ced547",
"b5cf60:b5d04d":"9928f27985b105146c570c3d36dc9586f8fa07b511a41187d8649f2f8a5e7ca7",
"b5cc30:b5cd1c":"7c579744327d6c734acc753ed64506552c93aceec4c3c6714f9b2ba823764433",
"b5c670:b5c761":"1dc9be3d0756796c4aa3ea92b48e03b54cea273621fd7f02d5fb70799fa25ac1",
"b75aa0:b75af9":"39a7df13e8c57e8900b6b6ee2de2a8fb87ccce8939fae61e997d66850d210946",
"d462f0:d46393":"6085d2e8ec55d7396c966946558a3b5f258e8eb701bd9665045c7fa9fb77083d"})
expected.update({"__ZN14UX2CardManager18PrivateStaticClassE":0x1035f2350,"__ZN19UXComAISpawnManager18PrivateStaticClassE":0x103614ad0,
"__ZN15FConfigCacheIni6GetStrEPKDsS1_S1_":0x10063d9e0,"__ZN7UObject16StaticLoadObjectEP6UClassPS_PKDsS4_jP11UPackageMapj":0x100134ec0,
"__ZN15FConfigCacheIni25Parse1ToNSectionOfStringsEPKDsS1_S1_R4TMapI7FString6TArrayIS3_17FDefaultAllocatorE20FDefaultSetAllocatorES1_":0x100639e80,
"__ZTV15FConfigCacheIni":0x1030c26b0,"__Z16XComContentPreGCv":0x100d104f0,"__Z17XComContentPostGCv":0x100d105a0,
"__Z22GRegisterPreGCCallbackPFvvEi":0x1011a9310,"__Z23GRegisterPostGCCallbackPFvvEi":0x1011a9340,
"__ZN7UAkBank8PostLoadEv":0x101148e30,"__ZN7UAkBank4LoadEv":0x101148e60,"__ZN8UAkEvent8PostLoadEv":0x101149770,
"__ZN14UAkAudioDevice3GetEv":0x101207b20,"__ZN14UAkAudioDevice8LoadBankEPKDsiRj":0x10120ca60,
"__ZN7UObject8PostLoadEv":0x100128770,"__ZN7UObject9AddToRootEv":0x10011c510})
ranges.update({"d46316:d46393":"00b7df4270a77f28988821e6d624995c38840c811aedff84b1718ff7e504db5f",
"d46393:d4657e":"11a05a95c5a921d8c70779c5561cbfd51602f5ba35692920326b2cf885d25a8c",
"d45d30:d46316":"ec4765e0a543972301962f879e3962412790effc9b8fe5241903598b3e53d341",
"d105b0:d107e1":"90a224ceb69414e07df4449f642a1a0a991393290dd12c4c7a240f8723a8b5e9",
"11a9310:11a9324":"1eb9b8de9bf404f0da5ebeac5792be6fc73473a4db7b2f6ec29c6c5ddf36d34b",
"11a9340:11a9354":"9c29bc5d162d44d035a2c51910b7abd9470a94353fef4983b14a7a8f20f9ca02",
"1148e30:1148f3b":"0171b2ee8c4d680be1646607bdfbb7dc9e55e8b79b0fe32147a6ecbec7f3a803",
"1149770:1149a31":"318e37d01ee0df6d41f756e2ccb1a0cd2790f88b5667c7ab3c58a74b27531d35",
"d104f0:d105a6":"80908750b734ba1f8c32517bb62ebe6d26feb1d51117a3a938c3aee7146a04bd",
"639e80:63a430":"808ab57a401a649f47f72a61d299a227405c9aa14244784a9577a7911e1f115d"})
with open(binary,"rb") as f:
 m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
 assert hashlib.sha256(m).hexdigest()=="850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3"
 for r,h in ranges.items():
  a,b=map(lambda x:int(x,16),r.split(":"));assert hashlib.sha256(m[a:b]).hexdigest()==h
 # Independently parse bounded dyld export trie, not nlist symbol heuristics.
 _,_,_,_,n,sz,*_=struct.unpack_from("<8I",m,0);p=32;export=None;symtab=None;indirect=None;stubs=None
 for _ in range(n):
  c,s=struct.unpack_from("<II",m,p);assert s>=8 and p+s<=32+sz
  if c==0x80000022:export=struct.unpack_from("<12I",m,p)[-2:]
  if c==2:symtab=struct.unpack_from("<6I",m,p)[2:]
  if c==0xb:indirect=struct.unpack_from("<20I",m,p)[14:16]
  if c==0x19:
   _,_,seg,vm,vms,fileoff,filesize,_,_,ns,_=struct.unpack_from("<II16sQQQQIIII",m,p)
   for i in range(ns):
    sec=struct.unpack_from("<16s16sQQIIIIIIII",m,p+72+80*i)
    if sec[0].rstrip(b"\0")==b"__stubs":stubs=sec

  p+=s
 assert export and symtab and indirect and stubs
 def stub_name(address):
  addr,extent=stubs[2:4];first,width=stubs[9:11];assert width>0 and addr<=address<addr+extent and (address-addr)%width==0
  i=first+(address-addr)//width;assert i<indirect[1]
  sym=struct.unpack_from("<I",m,indirect[0]+i*4)[0];assert sym<symtab[1]
  stringIndex=struct.unpack_from("<I",m,symtab[0]+sym*16)[0];assert stringIndex<symtab[3]
  start=symtab[2]+stringIndex;stop=m.find(b"\0",start,symtab[2]+symtab[3]);assert stop>=start
  return m[start:stop].decode("ascii")
 assert stub_name(0x10243dcd6)=="___bzero" and stub_name(0x10243ea98)=="_memcpy"
 off,size=export;end=off+size
 def uleb(p):
  v=0
  for shift in range(0,64,7):
   assert off<=p<end;x=m[p];p+=1;v|=(x&127)<<shift
   if not x&128:return v,p
  raise ValueError("trie ULEB cap")
 found={}
 # Follow only prefixes of requested names, with cycle/size controls.
 todo=[(off,"",frozenset())]
 while todo:
  p,name,parents=todo.pop();assert p not in parents and len(parents)<200;node=p
  length,p=uleb(p);term=p;assert term+length<end
  if length and name in expected:
   flags,q=uleb(term);assert flags&0x1b==0;address,q=uleb(q);assert q<=term+length
   assert name not in found or found[name]==0x100000000+address
   found[name]=0x100000000+address
  p=term+length;children=m[p];p+=1
  for _ in range(children):
   stop=m.find(b"\0",p,end);assert p<=stop and (p<stop or name in expected)
   edge=m[p:stop].decode("ascii");child,p=uleb(stop+1);full=name+edge
   if any(k.startswith(full) for k in expected):todo.append((off+child,full,parents|{node}))
 assert found==expected,(set(expected)-set(found),found)
 assert m[0x29f2080:0x29f2094].decode("utf-16le")=="TimeLimit\0"
 # Size literals are native static class constructor arguments.
 assert struct.unpack_from("<I",m,0xec24ac)[0]==0x288
 assert struct.unpack_from("<I",m,0xec096c)[0]==0x4d0
 # The field offset comes from both reads in the actual replication routine.
 assert struct.unpack_from("<I",m,0xecd611)[0]==0x2a4
 assert struct.unpack_from("<I",m,0xecd618)[0]==0x2a4
 def call(p):
  assert m[p]==0xe8;return 0x100000000+p+5+struct.unpack_from("<i",m,p+1)[0]
 assert call(0x14e837)==0x10243dcd6 # ___bzero stub
 assert call(0x1386af)==0x10243ea98 # _memcpy stub
 assert call(0x14e9b9)==expected["__ZN7UObject14InitPropertiesEPhiP6UClassS0_iPS_S3_P22FObjectInstancingGraph"]
 assert call(0xfff59a)==expected["__ZN6UWorld10SpawnActorEP6UClass5FNameRK13Feral_FVectorRK8FRotatorP6AActorjjSA_P5APawnjP6ULevel5ETeam"]
 assert m[0x29a8382:0x29a8394].decode("utf-16le")=="TheWorld\0"
 for callsite,symbol in {
  0x606b75:"__ZN7UObject11LoadPackageEP8UPackagePKDsj",
  0x606bc2:"__ZN7UObject23StaticFindObjectCheckedEP6UClassPS_PKDsj",
  0x606bd4:"__ZN7UObject9AddToRootEv",0x606bdc:"__ZN6UWorld4InitEv",
  0x607bef:"__ZN6UWorld11SetGameInfoERK4FURL",
  0x969525:"__ZN7UObject9SerializeER8FArchive",0x73be4:"__ZN7UObject9SerializeER8FArchive",
  0x96a8a5:"__Z19MakePrimitiveOctreej",0x96a8f5:"__Z13AllocateSceneP6UWorldjj",
  0x96a9f0:"__ZN6UWorld10SpawnBrushEv",0x96aa88:"__ZN6UModelC1EP6ABrushj",
  0x96ab8e:"__ZN6ULevel13SortActorListEv",
  0x974c11:"__ZN6UWorld10SpawnActorEP6UClass5FNameRK13Feral_FVectorRK8FRotatorP6AActorjjSA_P5APawnjP6ULevel5ETeam"}.items():assert call(callsite)==expected[symbol]
 assert 0x100606bce+struct.unpack_from("<i",m,0x606bca)[0]==expected["_GWorld"]
 assert struct.unpack_from("<Q",m,0x322eb30+16)[0]==expected["__ZTI15UObjectProperty"]
 assert all(struct.unpack_from("<Q",m,v-0x100000000+92*8)[0]==expected["__ZNK15UObjectProperty13SerializeItemER8FArchivePviS2_"] for v in (expected["__ZTV18UComponentProperty"],expected["__ZTV15UObjectProperty"]))
 assert call(0xb69b8f)==expected["__ZN11ULinkerLoad13IndexToObjectEi"]
 assert call(0xb6a596)==expected["__ZN6UClass16GetDefaultObjectEj"] and call(0xb6a81a)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert call(0x6a1a4)==expected["__ZN6ABrush27GetPrivateStaticClassABrushEPKDs"] and call(0x6a1ac)==expected["__ZN6ABrush34InitializePrivateStaticClassABrushEv"]
 assert 0x10006a195+struct.unpack_from("<i",m,0x6a191)[0]==expected["__ZN6ABrush18PrivateStaticClassE"]
 assert call(0x6a1fd)==expected["__ZN6UWorld10SpawnActorEP6UClass5FNameRK13Feral_FVectorRK8FRotatorP6AActorjjSA_P5APawnjP6ULevel5ETeam"]
 for site,symbol in {
  0x6d9e97:"__ZN7UObject9SerializeER8FArchive",0x6d9195:"__ZN21FStaticMeshRenderData9SerializeER8FArchiveP7UObjecti",
  0x6d6ffd:"__ZN21FPositionVertexBuffer9SerializeER8FArchivejj",0x6d7111:"__ZN23FStaticMeshVertexBuffer9SerializeER8FArchivej",
  0x6d732a:"__ZN18FColorVertexBuffer9SerializeER8FArchivej",0x6d7418:"__ZN21FRawStaticIndexBuffer9SerializeER8FArchivej"}.items():assert call(site)==expected[symbol]
 assert call(0x6da0be)==0x1006d9050 and call(0x6d6fe7)==0x1006d76f0 and call(0x6d795a)==0x100711920
 assert call(0xede98e)==0x10001e8c0 and call(0xedeaee)==expected["__ZN15UActorComponent15UpdateComponentEP15FSceneInterfaceP6AActorRK7FMatrixj"]
 assert 0x10001e8d2+struct.unpack_from("<i",m,0x1e8ce)[0]==expected["_GMath"]
 assert 0x1004daeec+struct.unpack_from("<i",m,0x4daee8)[0]==expected["_GMath"]
 assert struct.unpack_from("<4d",m,0x27ddaf0)==(3.141592653589793,3.141592653589793,0.00006103515625,0.00006103515625)
 assert struct.unpack_from("<4i",m,0x27bb790)==(0,1,2,3)
 assert stub_name(call(0xb93cfe))=="_sinf"
 assert call(0x24849d)==expected["__ZN7UObject9SerializeER8FArchive"]
 assert call(0x2484b4)==expected["__ZN16FUntypedBulkData9SerializeER8FArchiveP7UObjecti"] and call(0x248150)==expected["__ZN16FUntypedBulkData9SerializeER8FArchiveP7UObjecti"]
 assert call(0x2484dc)==0x100248220 and call(0x248436)==expected["__ZN16FTexture2DMipMap9SerializeER8FArchiveP7UObjecti"]
 assert struct.unpack_from("<f",m,0x27d6770)[0]==182.04444885253906
 assert call(0x69a07a)==0x10069b0d0 and call(0x69b2e4)==expected["__ZN15FStaticLODModel9SerializeER8FArchiveP7UObjecti"]
 assert call(0x6952bc)==0x100695120 and call(0x695cfd)==0x1006eb4a0
 assert call(0x6955f7)==expected["__ZlsR8FArchiveR25FSkeletalMeshVertexBuffer"]
 assert call(0x4ea585)==expected["__ZN18FMaterialShaderMap9SerializeER8FArchive"]
 assert call(0x4eabe2)==0x100510290 and call(0x4eabed)==0x10050ffe0 and call(0x4eac03)==0x100510520 and call(0x4eac1d)==0x100510900
 assert call(0x1dcf68)==expected["__ZN9FMaterial9SerializeER8FArchive"] and call(0xdf231b)==expected["__ZN9FMaterial9SerializeER8FArchive"]
 assert call(0xdf2352)==0x100510290 and call(0xdf235e)==0x10050ffe0 and call(0xdf2374)==0x100510520 and call(0xdf238d)==0x100510900
 assert 0x1001d301b+struct.unpack_from("<i",m,0x1d3017)[0]==expected["_GNullColorVertexBuffer"]
 assert struct.unpack_from("<Q",m,0x3301db0)[0]==expected["__ZTI15TGlobalResourceI22FNullColorVertexBufferE"]
 assert struct.unpack_from("<Q",m,0x3301db0+16)[0]==0x100524350
 assert m[0x52440e:0x524414]==bytes.fromhex("c700ffffffff")
 assert struct.unpack_from("<2f",m,0x27bdab8)==(-1.0,1.0)
 for offset,name in ((0x297b55a,"LocalToWorld"),(0x297b574,"LocalToWorldRotDeterminantFlip"),(0x297b5b2,"WorldToLocal")):
  assert m[offset:offset+2*(len(name)+1)].decode("utf-16le")==name+"\0"
 assert call(0x9c2319)==expected["__ZN21FUniformExpressionSet9SerializeER8FArchive"]
 assert [call(q) for q in (0xe00091,0xe0009d,0xe000a9,0xe000b5,0xe000c8)]==[0x100e19940,0x100e19940,0x100e00370,0x100e19940,0x1000f4d90]
 assert call(0xdf2695)==0x100e01370
 assert call(0x9bb4bc)==expected["__ZN25FMaterialShaderParameters4BindERK19FShaderParameterMap16EShaderFrequency"]
 for offset,name in ((0x29bcb66,"Uniform%sVector_%u"),(0x29bcb8c,"%sTexture2D_%u"),(0x29bcbaa,"%sTexture2D_%u_Sampler")):
  assert m[offset:offset+2*(len(name)+1)].decode("utf-16le")==name+"\0"
 assert struct.unpack_from("<Q",m,0x301eea8)[0]==0x1033466a8
 assert struct.unpack_from("<Q",m,0x33466b0)[0]==expected["__ZTI42FMaterialUniformExpressionTextureParameter"]
 assert struct.unpack_from("<Q",m,0x33466e8)[0]==0x100e1a8b0
 assert call(0xe1a890)==expected["__ZN33FMaterialUniformExpressionTexture9SerializeER8FArchive"]
 assert struct.unpack_from("<Q",m,0x32f1ad0)[0]==expected["__ZTI24FDefaultMaterialInstance"]
 assert struct.unpack_from("<Q",m,0x32f1af8)[0]==0x100219280
 assert struct.unpack_from("<4f",m,0x27bb740)==(0.,0.,0.,1.)
 assert 0x1010650f2+struct.unpack_from("<i",m,0x10650ee)[0]==0x1027bb740
 assert struct.unpack_from("<Q",m,0x32f1af0)[0]==0x1002191f0
 assert 0x100c8569c+struct.unpack_from("<i",m,0xc85698)[0]==expected["_GPixelFormats"]
 assert struct.unpack_from("<4I",m,0x3378a68)==(4,4,1,16)
 assert m[0xc857d3:0xc857dd]==bytes.fromhex("c780cc04000053000000")
 name="TBasePassPixelShaderFNoLightMapPolicyNoSkyLightWithoutTranslucentFOW"
 assert m[0x29cf2de:0x29cf2de+2*(len(name)+1)].decode("utf-16le")==name+"\0"
 assert 0x100c7a57a+struct.unpack_from("<i",m,0xc7a576)[0]==expected["__ZN20TBasePassPixelShaderI17FNoLightMapPolicyLj0ELj0EE10StaticTypeE"]
 assert call(0xc0595d)==0x100c499e0
 assert call(0xc49dae)==expected["__ZN16FShaderParameter4BindERK19FShaderParameterMapPKDsj"]
 assert call(0xc554fd)==0x100dfef30
 a,b,c=(struct.unpack_from("<2Q",m,o) for o in (0x27faa20,0x27faa40,0x27fa960))
 f=tuple((x&~y)|z for x,y,z in zip(a,b,c))
 assert f==(0x1bfffff000000fc,0x53480000000000) and f[0]&4 and f[1]&0x11000000000000
 mask=struct.unpack_from("<2Q",m,0x27c6380);assert not (f[0]&mask[0]&4) and not (f[1]&mask[1]&0x11000000000000)
 assert m[0x106196d:0x106197e]==bytes.fromhex("418b86c4010000c1e81483e00148c1e021")
 assert call(0x5579b4)==0x100ffc4a0
 assert struct.unpack_from("<d",m,0x27bd650)[0]==0.5
 assert call(0x336e68)==expected["__ZN6UWorld8IsServerEv"]
 assert call(0x337096)==expected["__ZN6UWorld14SpawnPlayActorEP7UPlayer8ENetRoleRK4FURLRK12FUniqueNetIdR7FStringh"]
 assert call(0x6a87e)==0x10006b060
 assert 0x10006b241+struct.unpack_from("<i",m,0x6b23d)[0]==expected["_ENGINE_Login"] and 0x10006a8ed+struct.unpack_from("<i",m,0x6a8e9)[0]==expected["_ENGINE_PostLogin"]
 assert call(0x11f9dd7)==expected["__ZN6UState9SerializeER8FArchive"]
 assert call(0x67afb)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert call(0x5330c1)==expected["__ZN7UObject15StaticLoadClassEP6UClassPS_PKDsS4_jP11UPackageMap"]
 assert call(0x5330c9)==expected["__ZN7UObject19GetTransientPackageEv"]
 assert call(0x5330f6)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert 0x100533102+struct.unpack_from("<i",m,0x5330fe)[0]==expected["_GEngine"]
 key="engine-ini:Engine.Engine.GameEngine"
 assert m[0x299b2a0:0x299b2a0+2*(len(key)+1)].decode("utf-16le")==key+"\0"
 assert struct.unpack_from("<Q",m,0x31775b8+16+0x398)[0]==expected["__ZN11UXComEngine4InitEv"]
 assert struct.unpack_from("<Q",m,0x31775b8+16+0x2b0)[0]==expected["__ZN11UXComEngine17GetContentManagerEv"]
 assert 0x10054d824+struct.unpack_from("<i",m,0x54d820)[0]==expected["_GEngine"]
 assert m[0xd4ddf4:0xd4ddfb]==bytes.fromhex("488b87d80c0000")
 assert call(0xd460db)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert m[0xd460e0:0xd460eb]==bytes.fromhex("498986880d000080486001")
 assert call(0xd46184)==expected["__ZN10FNameEntry8SetFlagsEy"]
 assert call(0xd465b6)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert m[0xd465bb:0xd465c2]==bytes.fromhex("498986d80c0000") and call(0xd465c5)==expected["__ZN19UXComContentManager4InitEv"]
 assert m[0x28c85c8:0x28c85d6]==b"ScriptWarning\0" and struct.unpack_from("<I",m,0x12405c)[0]==769
 assert call(0x12406f)==expected["__ZN5FName8HardcodeEP10FNameEntry"]
 assert m[0x126a1b:0x126a23]==bytes.fromhex("49c7042400000000")
 assert stub_name(0x10243e9f0)=="_mach_absolute_time"
 assert call(0xd4618c)==expected["__ZN7UEngine14GetARandomSeedEv"] and call(0xd46196)==expected["__ZN7UEngine14SetRandomSeedsEi"]
 assert call(0x5b3759)==expected["_QueryPerformanceCounter"] and call(0x5b362e)==expected["_macdoze_srand"]
 assert m[0x29a0cd6:0x29a0cde+10].decode("utf-16le").split("\0")[0]=="FIXEDSEED"
 assert m[0x5b3727:0x5b372e]==bytes.fromhex("83b8140a000000")
 assert m[0x54b53c:0x54b542]==bytes.fromhex("8b80180a0000") and m[0x5b366b:0x5b3671]==bytes.fromhex("8b80100a0000")
 assert m[0x5b3984:0x5b398a]==bytes.fromhex("89b71c0a0000")
 assert call(0xd461cb)==expected["__ZN9UNameList19InitializeNameListsEv"]
 assert call(0x1cb2cd)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert 0x1001cb2e6+struct.unpack_from("<i",m,0x1cb2e2)[0]==expected["_ENGINE_OnEngineInit"]
 assert 0x100d461e1+struct.unpack_from("<i",m,0xd461dd)[0]==expected["_XCOMGAME_BuildLocalization"]
 assert call(0xb7a26a)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert call(0xd46239)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"] and call(0xd4628b)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert struct.unpack_from("<Q",m,0x3103f98+16+0x298)[0]==expected["__ZN17UAnalyticsManager4InitEv"]
 assert call(0x8c2167)==expected["__ZN24UXComGameState_Analytics22BuildFiraxisMetricsSetEv"]
 assert struct.unpack_from("<Q",m,0x31775b8+16+0x2e8)[0]==expected["__ZN11UXComEngine15GetEventManagerEv"]
 assert struct.unpack_from("<Q",m,0x3109968+16+0x298)[0]==expected["__ZN15UX2EventManager16RegisterForEventER7UObject5FName15FScriptDelegatehiPS0_jS4_b"]
 assert struct.unpack_from("<Q",m,0x3109698+16+0x298)[0]==expected["__ZN21UX2AchievementTracker4InitEv"]
 assert struct.unpack_from("<Q",m,0x3109698+16+0x248)[0]==expected["__ZN7UObject12ProcessEventEP9UFunctionPvS2_"]
 assert call(0xd462f0)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert bytes(m[0x8eb565:0x8eb568])==bytes.fromhex("488d05") and 0x1008eb56c+struct.unpack_from("<i",m,0x8eb568)[0]==expected["_XCOMGAME_OnInit"]
 assert struct.unpack_from("<Q",m,0x31775b8+16+0x2c0)[0]==expected["__ZN11UXComEngine18GetProfileSettingsEv"]
 assert bytes(m[0xd4de04:0xd4de0b])==bytes.fromhex("488b87080d0000")
 assert call(0xd46355)==expected["__ZN7UObject21StaticConstructObjectEP6UClassPS_5FNameyS2_P13FOutputDeviceS2_P22FObjectInstancingGraph"]
 assert call(0xd4638e)==expected["__ZN15FConfigCacheIni6GetStrEPKDsS1_S1_"]
 assert call(0xd4651b)==expected["__ZN7UObject16StaticLoadObjectEP6UClassPS_PKDsS4_jP11UPackageMapj"]
 assert struct.unpack_from("<Q",m,0x30c26b0+16+0x28)[0]==expected["__ZN15FConfigCacheIni25Parse1ToNSectionOfStringsEPKDsS1_S1_R4TMapI7FString6TArrayIS3_17FDefaultAllocatorE20FDefaultSetAllocatorES1_"]
 assert call(0xd1060f)==expected["__Z22GRegisterPreGCCallbackPFvvEi"] and call(0xd10620)==expected["__Z23GRegisterPostGCCallbackPFvvEi"]
 assert call(0x1148e39)==expected["__ZN7UObject8PostLoadEv"] and call(0x1148ea3)==expected["__ZN14UAkAudioDevice3GetEv"] and call(0x1148eff)==expected["__ZN14UAkAudioDevice8LoadBankEPKDsiRj"]
 assert call(0xd106b1)==expected["__ZN7UObject9AddToRootEv"]
 print("PASS",len(found),"exact trie symbols,",len(ranges),"pinned constructor/world/linker/Spawn ranges; verified native component inheritance/serialization and CreateExport archetype/default path")
