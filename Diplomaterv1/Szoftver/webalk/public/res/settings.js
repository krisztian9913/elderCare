let map = L.map('mapSettings').setView([46.200909, 20.107864], 17);

var marker;

L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
    maxZoom: 19
  }).addTo(map);

map.setView([46.25, 20.15], 11);

function onMapClick(e)
{
    if(marker)
    {
        map.removeLayer(marker);
    }
    
    console.log(e.latlng);
    let lat = e.latlng.lat;
    let long = e.latlng.lng;

    marker = L.marker([lat, long]).addTo(map);
}

map.on('click', onMapClick);


